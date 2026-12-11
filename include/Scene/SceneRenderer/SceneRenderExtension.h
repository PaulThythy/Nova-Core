#ifndef SCENERENDEREXTENSION_H
#define SCENERENDEREXTENSION_H

#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "Api.h"
#include "Math/Camera.h"
#include "Renderer/RHI/RHI_RenderGraph.h"
#include "Renderer/RHI/RHI_RenderGraphBuilder.h"
#include "Renderer/RHI/RHI_ShaderUniforms.h"

namespace Nova::Core::Scene {
    class Scene;
}

namespace Nova::Core::Renderer {

    /** Render targets owned by the SceneRenderer graph, shared with extensions. */
    struct NOVA_API SceneRenderTargets {
        RHI::RHI_TextureHandle m_Color{};
        RHI::RHI_TextureHandle m_Depth{};
        RHI::RHI_TextureHandle m_ShadowMaps{};
        uint32_t m_Width = 0;
        uint32_t m_Height = 0;
    };

    struct NOVA_API SceneFrameTiming {
        float m_ElapsedTime = 0.0f;
        float m_DeltaTime = 0.0f;
    };

    /** Per-frame state handed to extensions while the SceneRenderer prepares a frame. */
    class NOVA_API SceneRenderFrame {
    public:
        SceneRenderFrame(const Scene::Scene& scene,
                         const Math::Camera& camera,
                         const SceneFrameTiming& timing,
                         uint32_t frameIndex,
                         const SceneRenderTargets& targets,
                         RHI::IRenderGraph& graph,
                         std::vector<RHI::InstanceGPU>& instances)
            : m_Scene(scene), m_Camera(camera), m_Timing(timing), m_FrameIndex(frameIndex),
              m_Targets(targets), m_Graph(graph), m_Instances(instances) {}

        const Scene::Scene& GetScene() const { return m_Scene; }
        const Math::Camera& GetCamera() const { return m_Camera; }
        const SceneFrameTiming& GetTiming() const { return m_Timing; }
        const SceneRenderTargets& GetTargets() const { return m_Targets; }
        RHI::IRenderGraph& GetRenderGraph() const { return m_Graph; }

        /**
         * Append instances to the shared `nova.instances` buffer.
         * Returns the index of the first appended instance (SceneInstanceBatch::m_FirstInstance).
         */
        uint32_t AppendInstances(std::span<const RHI::InstanceGPU> instances);

        /** Set the standard per-frame uniforms (m_Time, m_TimeDelta, m_FrameRate, m_Frame, m_Resolution). */
        void ApplyFrameUniforms(RHI::RHI_ShaderHandle shader) const;

    private:
        const Scene::Scene& m_Scene;
        const Math::Camera& m_Camera;
        const SceneFrameTiming& m_Timing;
        uint32_t m_FrameIndex;
        const SceneRenderTargets& m_Targets;
        RHI::IRenderGraph& m_Graph;
        std::vector<RHI::InstanceGPU>& m_Instances;
    };

    /**
     * Hook to add passes to the SceneRenderer graph without modifying the engine
     * (editor grid, selection outline, debug overlays...).
     *
     * Pass order: Shadow, Clear, [SetupPassesBeforeScene], Scene, [SetupPassesAfterScene], UI.
     * Color/depth are cleared by the engine: extension passes should Read + Write them.
     */
    class NOVA_API ISceneRenderExtension {
    public:
        virtual ~ISceneRenderExtension() = default;

        virtual void SetupPassesBeforeScene(RHI::RHI_RenderGraphBuilder& builder, const SceneRenderTargets& targets) { (void)builder; (void)targets; }
        virtual void SetupPassesAfterScene(RHI::RHI_RenderGraphBuilder& builder, const SceneRenderTargets& targets) { (void)builder; (void)targets; }

        /** Called once the graph exists and again after every resize (render targets are recreated). */
        virtual void OnRenderGraphReady(RHI::IRenderGraph& graph) { (void)graph; }

        /** Gather per-frame data (instances, uniforms) before the graph executes. */
        virtual void PrepareFrame(SceneRenderFrame& frame) { (void)frame; }
    };

} // namespace Nova::Core::Renderer

#endif // SCENERENDEREXTENSION_H