#include "Renderer/RHI/RHI_Renderer.h"

#include "Renderer/Backends/Vulkan/VK_Renderer.h"

#include <iostream>

namespace Nova::Core::Renderer::RHI {

    std::unique_ptr<IRenderer> IRenderer::Create(Core::GraphicsAPI api, const RHI_SwapchainDesc& desc) {
        std::unique_ptr<IRenderer> renderer;

        switch (api) {
        case Core::GraphicsAPI::Vulkan:
            renderer = std::make_unique<Backends::Vulkan::VK_Renderer>();
            break;
        default:
            NOVA_LOG_ERROR("IRenderer::Create - unsupported graphics API");
            return nullptr;
        }

        if (!renderer->Create(desc)) {
            NOVA_LOG_ERROR("IRenderer::Create - backend Create() failed");
            return nullptr;
        }

        return renderer;
    }

    void IRenderer::ClearMeshCache() {
        for (auto& [key, mesh] : m_MeshCache) {
            if (mesh) mesh->Release();
        }
        m_MeshCache.clear();
    }

    void IRenderer::ClearTextureCache() {
        for (auto& [key, texture] : m_TextureCache) {
            if (texture) texture->Release();
        }
        m_TextureCache.clear();
    }

} // namespace Nova::Core::Renderer::RHI