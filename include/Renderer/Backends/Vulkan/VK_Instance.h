#ifndef VK_INSTANCE_H
#define VK_INSTANCE_H

#include <cstdint>
#include <vector>
#include <volk.h>

#include "Api.h"

struct SDL_Window;

namespace Nova::Core::Renderer::Backends::Vulkan {

    class NOVA_API VK_Instance {
    public:
        VK_Instance() = default;
        ~VK_Instance() = default;

        /** `window` is required: SDL provides the instance extensions and the surface. */
        bool Create(SDL_Window* window, bool createSurface = true);
        void Destroy();

        // Initialization
        bool CreateInstance(SDL_Window* window);
        void DestroyInstance();

        // Surface management
        bool CreateSurface(SDL_Window* window);
        void DestroySurface();

        // Getters
        VkInstance GetInstance() const { return m_Instance; }
        VkSurfaceKHR GetSurface() const { return m_Surface; }

    private:
        VkInstance   m_Instance = VK_NULL_HANDLE;
        VkSurfaceKHR m_Surface = VK_NULL_HANDLE;
    };

} // namespace Nova::Core::Renderer::Backends::Vulkan

#endif // VK_INSTANCE_H