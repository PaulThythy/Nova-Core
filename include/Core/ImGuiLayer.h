#ifndef IMGUI_LAYER_H
#define IMGUI_LAYER_H

#include <SDL3/SDL.h>
#include <functional>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_vulkan.h"
#include "imgui_impl_sdlrenderer3.h"

#include "Api.h"
#include "Core/Layer.h"
#include "Events/Event.h"
#include "Core/Window.h"
#include "Core/GraphicsAPI.h"

namespace Nova::Core {

    class NV_API ImGuiLayer : public Layer {
    public:
        explicit ImGuiLayer(Window& window);
        ~ImGuiLayer() = default;

        virtual void OnAttach() override;
		virtual void OnDetach() override;
		virtual void OnEvent(Events::Event& e) override {}

        void Begin();
        void End();
        /** Vulkan multi-viewport: call after the main queue submit so secondary
         *  windows sample textures that have already been written this frame. */
        void RenderPlatformWindows();

        void BlockEvents(bool block) { m_BlockEvents = block; }

        void ProcessSDLEvent(const SDL_Event& e);

        void SetImGuiBackend(GraphicsAPI api);
        /**
         * Tear down the GPU renderer backend.
         * When restorePlatformOnly is true (layer transitions), re-init the
         * generic SDL3 platform backend so Begin() keeps working.
         * Pass false on full shutdown — the window may already be gone.
         */
        void DestroyImGuiBackend(GraphicsAPI api, bool restorePlatformOnly = true);

        // --- Vulkan-specific methods ---
        // Must be called by VK_Renderer before the layer is attached (or immediately after creation)
        void SetVulkanInitInfo(const ImGui_ImplVulkan_InitInfo& info);

        // must be called by the renderer each frame before ImGuiLayer::End()
        void SetVulkanCommandBuffer(VkCommandBuffer cmd) { m_CurrentCommandBuffer = cmd; }
        void SetVulkanBeforeRenderCallback(std::function<void()> callback) { m_VulkanBeforeRenderCallback = callback; }

    private:
        /** Tear down ImGui_ImplSDL3 if a platform backend is currently live. */
        void ShutdownPlatformBackend();
        /** Re-init the generic SDL3 platform backend (no GPU renderer). */
        void InitPlatformOnlyBackend();

        bool m_BlockEvents = true;
        Window& m_Window;
        GraphicsAPI m_GraphicsAPI;

        bool m_IsRendererInitialized = false;
        bool m_IsRendererInitializedWithoutBackend = false;

        ImGui_ImplVulkan_InitInfo m_VulkanInitInfo{};
        VkCommandBuffer m_CurrentCommandBuffer = VK_NULL_HANDLE;
        std::function<void()> m_VulkanBeforeRenderCallback;
    };

} // namespace Nova::Core

#endif // IMGUI_LAYER_H