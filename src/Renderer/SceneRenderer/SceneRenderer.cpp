#include "Renderer/SceneRenderer/SceneRenderer.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

#include "Asset/AssetManager.h"
#include "Asset/Assets/ShaderAsset.h"
#include "Core/Assert.h"
#include "Core/Log.h"
#include "Math/AABB.h"
#include "Math/Light.h"
#include "Scene/Components/LightComponent.h"
#include "Scene/Components/MeshComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Scene.h"

namespace Nova::Core::Renderer {

    using namespace Nova::Core::Scene::Components;

    namespace {

        std::shared_ptr<Asset::Assets::ShaderAsset> LoadShader(const std::filesystem::path& uri) {
            auto shader = Asset::AssetManager::Get().AcquireAndLoad<Asset::Assets::ShaderAsset>(uri);
            if (shader && !shader->IsLoaded()) {
                NOVA_LOG_WARN(("Failed to compile shader asset: " + uri.generic_string()).c_str());
                if (!shader->GetLastLog().empty())
                    NOVA_LOG_WARN(shader->GetLastLog().c_str());
            }
            return shader;
        }

    } // namespace

    // ---------------------------------------------------------------------
    // SceneRenderFrame
    // ---------------------------------------------------------------------

    uint32_t SceneRenderFrame::AppendInstances(std::span<const RHI::InstanceGPU> instances) {
        const uint32_t first = static_cast<uint32_t>(m_Instances.size());
        m_Instances.insert(m_Instances.end(), instances.begin(), instances.end());
        return first;
    }

    void SceneRenderFrame::ApplyFrameUniforms(RHI::RHI_ShaderHandle handle) const {
        auto* shader = m_Graph.GetShader(handle);
        if (!shader)
            return;

        const float dt = m_Timing.m_DeltaTime;
        shader->SetParameter("m_Time", m_Timing.m_ElapsedTime);
        shader->SetParameter("m_TimeDelta", dt);
        shader->SetParameter("m_FrameRate", dt > 0.0f ? 1.0f / dt : 0.0f);
        shader->SetParameter("m_Frame", static_cast<int>(m_FrameIndex));
        shader->SetParameter("m_Resolution", glm::vec3(
            static_cast<float>(m_Targets.m_Width), static_cast<float>(m_Targets.m_Height), 1.0f));
    }

    // ---------------------------------------------------------------------
    // SceneRenderer
    // ---------------------------------------------------------------------

    SceneRenderer::~SceneRenderer() {
        Shutdown();
    }

    bool SceneRenderer::Initialize(RHI::IRenderer& renderer, const SceneRendererDesc& desc) {
        Shutdown();

        m_Renderer = &renderer;
        m_Extensions = desc.m_Extensions;
        m_Targets.m_Width = std::max(desc.m_Width, 1u);
        m_Targets.m_Height = std::max(desc.m_Height, 1u);

        RHI::RHI_RenderGraphBuilder fg;

        const auto backbuffer = fg.ImportTexture({
            m_Targets.m_Width,
            m_Targets.m_Height,
            RHI::RHI_TextureFormat::RGBA8,
            RHI::RHI_TextureUsage::ColorAttachment,
        }, RHI::RHI_ResourceState::Present);

        const RHI::RHI_TextureHandle color = fg.CreateTexture({
            m_Targets.m_Width,
            m_Targets.m_Height,
            RHI::RHI_TextureFormat::RGBA8,
            RHI::RHI_TextureUsage::ColorAttachment | RHI::RHI_TextureUsage::Sampled,
        });

        const RHI::RHI_TextureHandle depth = fg.CreateTexture({
            m_Targets.m_Width,
            m_Targets.m_Height,
            RHI::RHI_TextureFormat::Depth32,
            RHI::RHI_TextureUsage::DepthAttachment | RHI::RHI_TextureUsage::Sampled,
        });

        const RHI::RHI_TextureHandle shadowMaps = fg.CreateTexture({
            RHI::SHADOW_MAP_RESOLUTION,
            RHI::SHADOW_MAP_RESOLUTION,
            RHI::RHI_TextureFormat::Depth32,
            RHI::RHI_TextureUsage::DepthAttachment | RHI::RHI_TextureUsage::Sampled,
            RHI::MAX_SHADOW_MAPS,
            /*m_ResizeWithViewport*/ false,
            /*m_ComparisonSampler*/ true,
        });

        m_Targets.m_Color = color;
        m_Targets.m_Depth = depth;
        m_Targets.m_ShadowMaps = shadowMaps;

        RegisterShaders(fg);

        fg.AddPass("Shadow",
            [&](RHI::RHI_PassBuilder& b) {
                b.Write(shadowMaps);
            },
            [this](RHI::IPassContext& ctx) {
                RenderShadowPass(ctx);
            });

        // Writing without reading clears color + depth, so every later pass can load them.
        fg.AddPass("Clear",
            [&](RHI::RHI_PassBuilder& b) {
                b.Write(color);
                b.Write(depth);
            },
            [](RHI::IPassContext& /*ctx*/) {});

        for (ISceneRenderExtension* extension : m_Extensions)
            extension->SetupPassesBeforeScene(fg, m_Targets);

        fg.AddPass("Scene",
            [&](RHI::RHI_PassBuilder& b) {
                b.Read(color);
                b.Write(color);
                b.Read(depth);
                b.Write(depth);
                b.Read(shadowMaps);
            },
            [this](RHI::IPassContext& ctx) {
                RenderScenePass(ctx);
            });

        for (ISceneRenderExtension* extension : m_Extensions)
            extension->SetupPassesAfterScene(fg, m_Targets);

        // Swapchain pass: ImGui records into it during presentation.
        fg.AddPass("UI",
            [&](RHI::RHI_PassBuilder& b) {
                b.Write(backbuffer);
                b.PresentOnly();
            },
            [](RHI::IPassContext& /*ctx*/) {});

        m_Renderer->SetRenderGraph(fg.Build(m_Renderer->GetGraphicsAPI()));
        if (!m_Renderer->GetRenderGraph()) {
            NOVA_LOG_ERROR("SceneRenderer: failed to build the render graph.");
            m_Renderer = nullptr;
            return false;
        }

        m_AABBWireframeMesh = RHI::RHI_Mesh::CreateUnitAABBWireframe(glm::vec3(0.0f, 1.0f, 0.0f));

        NotifyRenderGraphReady();
        return true;
    }

    void SceneRenderer::Shutdown() {
        // The render graph stays owned by the renderer; IRenderer::Destroy releases it.
        m_Renderer = nullptr;
        m_Extensions.clear();
        m_Camera = nullptr;
        m_Targets = {};
        m_AABBWireframeMesh.reset();
        m_GpuLights.clear();
        m_SceneBatches = {};
        m_AABBBatches.clear();
        m_FrameInstances.clear();
    }

    void SceneRenderer::RegisterShaders(RHI::RHI_RenderGraphBuilder& fg) {
        auto sceneVert = LoadShader("Engine://Shaders/Scene.vert.slang");
        auto sceneFrag = LoadShader("Engine://Shaders/Scene.frag.slang");
        auto unlitFrag = LoadShader("Engine://Shaders/Unlit.frag.slang");
        auto shadowVert = LoadShader("Engine://Shaders/Shadow.vert.slang");
        auto normalsFrag = LoadShader("Engine://Shaders/NormalsDebug.frag.slang");
        auto positionsFrag = LoadShader("Engine://Shaders/PositionsDebug.frag.slang");
        auto vertexColorFrag = LoadShader("Engine://Shaders/VertexColor.frag.slang");
        auto depthFrag = LoadShader("Engine://Shaders/DepthDebug.frag.slang");

        m_SceneShader = fg.RegisterShader({
            .m_Name = "Scene",
            .m_Vertex = sceneVert,
            .m_Fragment = sceneFrag,
            .m_VertexLayout = RHI::RHI_VertexLayout::Mesh,
        });
        m_UnlitShader = fg.RegisterShader({
            .m_Name = "Unlit",
            .m_Vertex = sceneVert,
            .m_Fragment = unlitFrag,
            .m_VertexLayout = RHI::RHI_VertexLayout::Mesh,
        });
        m_WireframeShader = fg.RegisterShader({
            .m_Name = "SceneWireframe",
            .m_Vertex = sceneVert,
            .m_Fragment = sceneFrag,
            .m_VertexLayout = RHI::RHI_VertexLayout::Mesh,
            .m_CullMode = RHI::RHI_CullMode::None,
            .m_PolygonMode = RHI::RHI_PolygonMode::Line,
        });
        m_ShadowShader = fg.RegisterShader({
            .m_Name = "Shadow",
            .m_Vertex = shadowVert,
            .m_Fragment = nullptr,
            .m_VertexLayout = RHI::RHI_VertexLayout::Mesh,
            .m_AlphaBlend = false,
            .m_DepthTest = true,
            .m_DepthWrite = true,
            .m_DepthOnly = true,
            .m_CullMode = RHI::RHI_CullMode::Front,
            .m_DepthBiasConstant = 0.5f,
            .m_DepthBiasSlope = 1.0f,
        });
        m_NormalsShader = fg.RegisterShader({
            .m_Name = "NormalsDebug",
            .m_Vertex = sceneVert,
            .m_Fragment = normalsFrag,
            .m_VertexLayout = RHI::RHI_VertexLayout::Mesh,
        });
        m_PositionsShader = fg.RegisterShader({
            .m_Name = "PositionsDebug",
            .m_Vertex = sceneVert,
            .m_Fragment = positionsFrag,
            .m_VertexLayout = RHI::RHI_VertexLayout::Mesh,
        });
        m_VertexColorShader = fg.RegisterShader({
            .m_Name = "VertexColor",
            .m_Vertex = sceneVert,
            .m_Fragment = vertexColorFrag,
            .m_VertexLayout = RHI::RHI_VertexLayout::Mesh,
        });
        m_DepthShader = fg.RegisterShader({
            .m_Name = "DepthDebug",
            .m_Vertex = sceneVert,
            .m_Fragment = depthFrag,
            .m_VertexLayout = RHI::RHI_VertexLayout::Mesh,
        });
        m_AABBShader = fg.RegisterShader({
            .m_Name = "AABBDebug",
            .m_Vertex = sceneVert,
            .m_Fragment = vertexColorFrag,
            .m_VertexLayout = RHI::RHI_VertexLayout::Mesh,
            .m_PrimitiveTopology = RHI::RHI_PrimitiveTopology::Lines,
            .m_DepthTest = false,
            .m_DepthWrite = false,
            .m_CullMode = RHI::RHI_CullMode::None,
        });
    }

    void SceneRenderer::NotifyRenderGraphReady() {
        auto* graph = m_Renderer ? m_Renderer->GetRenderGraph() : nullptr;
        if (!graph)
            return;

        graph->BindEngineShadowMaps(m_Targets.m_ShadowMaps);
        for (ISceneRenderExtension* extension : m_Extensions)
            extension->OnRenderGraphReady(*graph);
    }

    void SceneRenderer::Resize(uint32_t width, uint32_t height) {
        NOVA_ASSERT_MSG(m_Renderer, "SceneRenderer is not initialized.");
        if (width == 0 || height == 0)
            return;

        m_Targets.m_Width = width;
        m_Targets.m_Height = height;
        m_Renderer->Resize(static_cast<int>(width), static_cast<int>(height));
        NotifyRenderGraphReady();
    }

    RHI::RHI_ShaderHandle SceneRenderer::GetActiveSceneShader() const {
        switch (m_RenderDebugMode) {
            case RenderDebugMode::Unlit:       return m_UnlitShader;
            case RenderDebugMode::Wireframe:   return m_WireframeShader;
            case RenderDebugMode::Normals:     return m_NormalsShader;
            case RenderDebugMode::Positions:   return m_PositionsShader;
            case RenderDebugMode::VertexColor: return m_VertexColorShader;
            case RenderDebugMode::Depth:       return m_DepthShader;
            case RenderDebugMode::Lit:
            default:
                return m_SceneShader;
        }
    }

    const RHI::RHI_EngineParameterBlock* SceneRenderer::GetEngine() const {
        auto* graph = m_Renderer ? m_Renderer->GetRenderGraph() : nullptr;
        return graph ? graph->GetEngineParameterBlock() : nullptr;
    }

    void SceneRenderer::PrepareFrame(const Scene::Scene& scene, const Math::Camera& camera, const SceneFrameTiming& timing) {
        NOVA_ASSERT_MSG(m_Renderer, "SceneRenderer is not initialized.");
        auto* graph = m_Renderer->GetRenderGraph();
        if (!graph)
            return;

        m_Camera = &camera;

        UploadLights(scene);
        UploadSceneUniforms(0);

        m_SceneBatches = BuildRenderBatches(scene, 0);
        m_FrameInstances = std::move(m_SceneBatches.m_Instances);
        m_SceneBatches.m_Instances.clear();

        GatherAABBInstances(scene, m_FrameInstances);

        SceneRenderFrame frame(scene, camera, timing, m_FrameIndex, m_Targets, *graph, m_FrameInstances);
        for (RHI::RHI_ShaderHandle shader : {
                 m_SceneShader, m_UnlitShader, m_WireframeShader, m_ShadowShader, m_NormalsShader,
                 m_PositionsShader, m_VertexColorShader, m_DepthShader, m_AABBShader }) {
            frame.ApplyFrameUniforms(shader);
        }
        for (ISceneRenderExtension* extension : m_Extensions)
            extension->PrepareFrame(frame);

        UploadInstances(m_FrameInstances);
        ++m_FrameIndex;
    }

    void SceneRenderer::UploadLights(const Scene::Scene& scene) {
        m_GpuLights.clear();
        const auto& registry = scene.GetRegistry();
        auto view = registry.view<const TransformComponent, const LightComponent>();

        int nextShadow = 0;
        for (auto entity : view) {
            if (m_GpuLights.size() >= RHI::MAX_LIGHTS)
                break;

            const auto& lc = view.get<const LightComponent>(entity);
            if (!lc.m_Light)
                continue;

            const Math::Light& light = *lc.m_Light;
            const glm::mat4 world = scene.GetWorldTransform(entity);
            const glm::vec3 position = glm::vec3(world[3]);
            // Directional / Spot: beam from world rotation (local +X).
            glm::vec3 travelDir{ 0.0f };
            if (light.m_Type == Math::LightType::Directional || light.m_Type == Math::LightType::Spot) {
                travelDir = glm::mat3(world) * Math::LightLocalBeamAxis();
                const float len2 = glm::dot(travelDir, travelDir);
                travelDir = len2 > 1e-12f ? (travelDir / std::sqrt(len2)) : Math::LightLocalBeamAxis();
            }

            RHI::LightGPU gpu{};
            gpu.m_Type = static_cast<int>(light.m_Type);
            gpu.m_Intensity = light.m_Intensity;
            gpu.m_Color = light.m_Color;
            gpu.m_Range = light.m_Range;
            gpu.m_Direction = travelDir;
            gpu.m_InnerConeCos = light.InnerCos();
            gpu.m_Position = position;
            gpu.m_OuterConeCos = light.OuterCos();
            gpu.m_ShadowBiasConstant = light.m_ShadowBiasConstant;
            gpu.m_ShadowBiasSlope = light.m_ShadowBiasSlope;
            gpu.m_ShadowNormalBias = light.m_ShadowNormalBias;
            gpu.m_CastShadow = 0;
            gpu.m_ShadowMapIndex = -1;

            const bool canShadow = light.m_LightShadow
                && (light.m_Type == Math::LightType::Directional || light.m_Type == Math::LightType::Spot)
                && nextShadow < static_cast<int>(RHI::MAX_SHADOW_MAPS);
            if (canShadow) {
                gpu.m_CastShadow = 1;
                gpu.m_ShadowMapIndex = nextShadow++;
                gpu.m_LightViewProj = Math::BuildLightViewProj(
                    light.m_Type, position, travelDir, light.m_Range, light.m_OuterCone,
                    RHI::SHADOW_DIR_ORTHO_HALF_EXTENT);
            }

            m_GpuLights.push_back(gpu);
        }

        const auto* engine = GetEngine();
        if (!engine || !engine->m_Scene.m_Lights.IsValid() || m_GpuLights.empty())
            return;

        m_Renderer->UpdateGpuBuffer(
            engine->m_Scene.m_Lights,
            m_GpuLights.data(),
            sizeof(RHI::LightGPU) * m_GpuLights.size(),
            0);
    }

    void SceneRenderer::UploadSceneUniforms(int lightIndex) {
        NOVA_ASSERT_MSG(m_Camera, "Camera is not bound for this frame.");

        const auto* engine = GetEngine();
        if (!engine || !engine->m_Scene.m_Uniforms.IsValid())
            return;

        RHI::SceneUniforms scene{};
        scene.m_Camera.m_View = m_Camera->GetViewMatrix();
        scene.m_Camera.m_Proj = m_Camera->GetProjectionMatrix();
        scene.m_Camera.m_ViewProj = scene.m_Camera.m_Proj * scene.m_Camera.m_View;
        scene.m_Camera.m_InvViewProj = glm::inverse(scene.m_Camera.m_ViewProj);
        scene.m_Camera.m_Position = m_Camera->m_LookFrom;
        scene.m_LightCount = static_cast<int>(m_GpuLights.size());
        scene.m_LightIndex = lightIndex;

        m_Renderer->UpdateGpuBuffer(engine->m_Scene.m_Uniforms, &scene, sizeof(scene), 0);
    }

    void SceneRenderer::GatherAABBInstances(const Scene::Scene& scene, std::vector<RHI::InstanceGPU>& instances) {
        m_AABBBatches.clear();
        if (!m_ShowAABB || !m_AABBWireframeMesh)
            return;

        const uint32_t first = static_cast<uint32_t>(instances.size());
        const auto& registry = scene.GetRegistry();
        auto view = registry.view<const TransformComponent, const MeshComponent>();
        for (auto entity : view) {
            const auto& mc = view.get<const MeshComponent>(entity);
            if (!mc.m_AABBTree.IsBuilt())
                continue;

            const glm::mat4 entityTransform = scene.GetWorldTransform(entity);
            for (const auto& node : mc.m_AABBTree.GetNodes()) {
                // Transform corners then re-bound so the debug box stays world axis-aligned.
                const Math::AABB worldBounds = Math::TransformAABB(node.m_Bounds, entityTransform);
                RHI::InstanceGPU& instance = instances.emplace_back();
                instance.m_Model = Math::AABBToModelMatrix(worldBounds);
                instance.m_MaterialIndex = 0;
            }
        }

        const uint32_t count = static_cast<uint32_t>(instances.size()) - first;
        if (count > 0)
            m_AABBBatches.push_back({ kInvalidUUID, m_AABBWireframeMesh, first, count });
    }

    void SceneRenderer::UploadInstances(const std::vector<RHI::InstanceGPU>& instances) {
        const auto* engine = GetEngine();
        if (!engine || !engine->m_Instances.IsValid() || !engine->m_Materials.IsValid())
            return;

        RHI::EnsureGpuBufferCapacity(
            *m_Renderer, engine->m_Instances, std::max(static_cast<uint32_t>(instances.size()), 1u));
        RHI::EnsureGpuBufferCapacity(
            *m_Renderer, engine->m_Materials, std::max(static_cast<uint32_t>(m_SceneBatches.m_Materials.size()), 1u));

        if (!instances.empty()) {
            RHI::UpdateStructuredBufferRange<RHI::InstanceGPU>(
                *m_Renderer, engine->m_Instances, std::span<const RHI::InstanceGPU>(instances), 0);
        }
        if (!m_SceneBatches.m_Materials.empty()) {
            RHI::UpdateStructuredBufferRange<RHI::MaterialGPU>(
                *m_Renderer, engine->m_Materials, std::span<const RHI::MaterialGPU>(m_SceneBatches.m_Materials), 0);
        }
    }

    void SceneRenderer::RenderScenePass(RHI::IPassContext& ctx) {
        DrawInstanceBatches(ctx, GetActiveSceneShader(), m_SceneBatches.m_Batches);
        if (m_ShowAABB)
            DrawInstanceBatches(ctx, m_AABBShader, m_AABBBatches, RHI::RHI_PrimitiveTopology::Lines);
    }

    void SceneRenderer::RenderShadowPass(RHI::IPassContext& ctx) {
        if (!m_Targets.m_ShadowMaps.IsValid() || !m_Camera)
            return;

        // Clear every layer so `nova.shadowMaps` is valid even for lights without shadows.
        for (uint32_t layer = 0; layer < RHI::MAX_SHADOW_MAPS; ++layer) {
            ctx.BeginDepthLayer(m_Targets.m_ShadowMaps, layer, true);
            ctx.EndDepthLayer();
        }

        if (!ctx.GetShader(m_ShadowShader) || m_SceneBatches.m_Batches.empty())
            return;

        for (size_t lightIdx = 0; lightIdx < m_GpuLights.size(); ++lightIdx) {
            const auto& light = m_GpuLights[lightIdx];
            if (!light.m_CastShadow || light.m_ShadowMapIndex < 0)
                continue;

            ctx.BeginDepthLayer(m_Targets.m_ShadowMaps, static_cast<uint32_t>(light.m_ShadowMapIndex), true);
            const float angleFactor = Math::ShadowAngleBiasFactor(light.m_Direction);
            const float typeScale = (light.m_Type == static_cast<int>(Math::LightType::Spot)) ? 0.35f : 1.0f;
            ctx.SetDepthBias(
                light.m_ShadowBiasConstant * angleFactor * typeScale,
                light.m_ShadowBiasSlope * angleFactor * typeScale);

            UploadSceneUniforms(static_cast<int>(lightIdx));
            DrawInstanceBatches(ctx, m_ShadowShader, m_SceneBatches.m_Batches);

            ctx.EndDepthLayer();
        }

        // Restore scene light index after shadow recording.
        UploadSceneUniforms(0);
    }

} // namespace Nova::Core::Renderer