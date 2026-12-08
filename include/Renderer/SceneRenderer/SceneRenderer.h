#ifndef SCENERENDERER_H
#define SCENERENDERER_H

#include <memory>
#include <vector>

#include "Api.h"
#include "Math/Camera.h"
#include "Renderer/RHI/RHI_Mesh.h"
#include "Renderer/RHI/RHI_Renderer.h"
#include "Renderer/RHI/RHI_ShaderUniforms.h"
#include "Renderer/SceneRenderer/RenderDebugMode.h"
#include "Renderer/SceneRenderer/SceneRenderBatches.h"
#include "Renderer/SceneRenderer/SceneRenderExtension.h"

namespace Nova::Core::Scene {
    class Scene;
}

namespace Nova::Core::Renderer {

    struct NOVA_API SceneRendererDesc {
        uint32_t m_Width = 1280;
        uint32_t m_Height = 720;
        /** Non-owning; each extension must outlive the SceneRenderer. */
        std::vector<ISceneRenderExtension*> m_Extensions;
    };

    /**
     * Renders a Scene through a camera into an offscreen color target (shadows, lit/debug
     * shading, optional AABB overlay). Builds and owns the render graph of `renderer`.
     *
     * Frame usage:
     *   renderer.BeginFrame();
     *   sceneRenderer.PrepareFrame(scene, camera, timing);
     *   renderer.RenderFrame();
     *   renderer.EndFrame();
     */
    class NOVA_API SceneRenderer {
    public:
        SceneRenderer() = default;
        ~SceneRenderer();

        SceneRenderer(const SceneRenderer&) = delete;
        SceneRenderer& operator=(const SceneRenderer&) = delete;

        bool Initialize(RHI::IRenderer& renderer, const SceneRendererDesc& desc);
        void Shutdown();
        bool IsInitialized() const { return m_Renderer != nullptr; }

        void Resize(uint32_t width, uint32_t height);

        /** Upload lights, uniforms and instances. Call between IRenderer::BeginFrame and RenderFrame. */
        void PrepareFrame(const Scene::Scene& scene, const Math::Camera& camera, const SceneFrameTiming& timing);

        const SceneRenderTargets& GetTargets() const { return m_Targets; }
        RHI::RHI_TextureHandle GetSceneColor() const { return m_Targets.m_Color; }
        RHI::RHI_TextureHandle GetSceneDepth() const { return m_Targets.m_Depth; }

        void SetRenderDebugMode(RenderDebugMode mode) { m_RenderDebugMode = mode; }
        RenderDebugMode GetRenderDebugMode() const { return m_RenderDebugMode; }

        void SetShowAABB(bool show) { m_ShowAABB = show; }
        bool IsAABBVisible() const { return m_ShowAABB; }

    private:
        void RegisterShaders(RHI::RHI_RenderGraphBuilder& builder);
        void NotifyRenderGraphReady();

        RHI::RHI_ShaderHandle GetActiveSceneShader() const;
        const RHI::RHI_EngineParameterBlock* GetEngine() const;

        void UploadLights(const Scene::Scene& scene);
        void UploadSceneUniforms(int lightIndex);
        void GatherAABBInstances(const Scene::Scene& scene, std::vector<RHI::InstanceGPU>& instances);
        void UploadInstances(const std::vector<RHI::InstanceGPU>& instances);

        void RenderShadowPass(RHI::IPassContext& ctx);
        void RenderScenePass(RHI::IPassContext& ctx);

        RHI::IRenderer* m_Renderer = nullptr;
        std::vector<ISceneRenderExtension*> m_Extensions;

        SceneRenderTargets m_Targets;
        const Math::Camera* m_Camera = nullptr;
        uint32_t m_FrameIndex = 0;

        RHI::RHI_ShaderHandle m_SceneShader{};
        RHI::RHI_ShaderHandle m_UnlitShader{};
        RHI::RHI_ShaderHandle m_WireframeShader{};
        RHI::RHI_ShaderHandle m_ShadowShader{};
        RHI::RHI_ShaderHandle m_NormalsShader{};
        RHI::RHI_ShaderHandle m_PositionsShader{};
        RHI::RHI_ShaderHandle m_VertexColorShader{};
        RHI::RHI_ShaderHandle m_DepthShader{};
        RHI::RHI_ShaderHandle m_AABBShader{};

        RenderDebugMode m_RenderDebugMode = RenderDebugMode::Lit;
        bool m_ShowAABB = false;

        std::shared_ptr<RHI::RHI_Mesh> m_AABBWireframeMesh;
        std::vector<RHI::LightGPU> m_GpuLights;
        SceneRenderBatches m_SceneBatches;
        std::vector<SceneInstanceBatch> m_AABBBatches;
        std::vector<RHI::InstanceGPU> m_FrameInstances;
    };

} // namespace Nova::Core::Renderer

#endif // SCENERENDERER_H