#include "Renderer/Backends/Vulkan/VK_Renderer.h"
#include "Renderer/Backends/Vulkan/VK_Common.h"

#include "Core/Application.h"
#include "Core/Assert.h"
#include "Core/ImGuiLayer.h"
#include "Core/Log.h"
#include "Core/Profiler.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <vector>

namespace Nova::Core::Renderer::Backends::Vulkan {

    std::vector<VkImageView> VK_Renderer::GetSwapchainImageViews() const {
        std::vector<VkImageView> views;
        const auto& images = m_VKSwapchain.GetImages();
        views.reserve(images.size());
        for (const auto& img : images)
            views.push_back(img.m_ImageView);
        return views;
    }

    VK_RenderGraph* VK_Renderer::GetVKRenderGraph() const {
        return dynamic_cast<VK_RenderGraph*>(m_RenderGraph.get());
    }

    void VK_Renderer::WarnIfNoRenderGraph(const char* operation) const {
        if (!m_RenderGraph || !m_RenderGraph->IsCompiled()) {
            NOVA_LOG_WARN(("VK_Renderer: no render graph bound — " + std::string(operation)).c_str());
        }
    }

    VkCommandBuffer VK_Renderer::GetCurrentCommandBuffer() {
        if (!m_FrameActive) return VK_NULL_HANDLE;
        const uint32_t imageIndex = m_VKSwapchain.GetAcquiredImageIndex();
        const auto& cmdBuffers = m_VKSwapchain.GetCommandBuffers();
        if (imageIndex >= cmdBuffers.size()) return VK_NULL_HANDLE;
        return cmdBuffers[imageIndex];
    }

    static VK_PresentMode ToVKPresentMode(RHI::RHI_PresentMode mode) {
        switch (mode) {
        case RHI::RHI_PresentMode::Immediate:  return VK_PresentMode::Immediate;
        case RHI::RHI_PresentMode::Default:    return VK_PresentMode::Default;
        case RHI::RHI_PresentMode::LowLatency: return VK_PresentMode::LowLatency;
        }
        return VK_PresentMode::LowLatency;
    }

    static VK_SwapchainDesc ToVKSwapchainDesc(const RHI::RHI_SwapchainDesc& desc) {
        VK_SwapchainDesc out{};
        out.m_Window = desc.m_Window;
        out.m_FramesInFlight = desc.m_FramesInFlight;
        out.m_CreateSurface = desc.m_CreateSurface;
        out.m_EnableSwapchain = desc.m_EnableSwapchain;
        out.m_Width = desc.m_Width;
        out.m_Height = desc.m_Height;
        out.m_PreferredPresentMode = ToVKPresentMode(desc.m_PreferredPresentMode);
        return out;
    }

    bool VK_Renderer::Create(const RHI::RHI_SwapchainDesc& desc) {
        return Create(ToVKSwapchainDesc(desc));
    }

    bool VK_Renderer::Create(const VK_SwapchainDesc& desc) {
        m_SwapchainDesc = desc;
        NOVA_LOG_INFO("Creating Vulkan renderer (instance, device, swapchain)...");

        const std::vector<const char*> deviceExtensions = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };

        if (!m_VKInstance.Create(desc.m_Window, desc.m_CreateSurface)) {
            NOVA_LOG_ERROR("VK_Instance::Create failed");
            return false;
        }

        if (!m_VKDevice.Create(m_VKInstance.GetInstance(), m_VKInstance.GetSurface(), deviceExtensions)) {
            NOVA_LOG_ERROR("VK_Device::Create failed");
            return false;
        }

        if (!m_MemoryAllocator.Create(
                m_VKInstance.GetInstance(),
                m_VKDevice.GetPhysicalDevice(),
                m_VKDevice.GetDevice(),
                VK_API_VERSION_1_3)) {
            NOVA_LOG_ERROR("VK_MemoryAllocator::Create failed");
            return false;
        }

        if (desc.m_EnableSwapchain && m_VKInstance.GetSurface() != VK_NULL_HANDLE) {
            if (!m_VKSwapchain.Create(
                    m_VKDevice.GetPhysicalDevice(),
                    m_VKDevice.GetDevice(),
                    m_VKInstance.GetSurface(),
                    m_VKDevice.GetGraphicsQueue(),
                    m_VKDevice.GetPresentQueue(),
                    m_VKDevice.GetGraphicsQueueFamily(),
                    m_VKDevice.GetPresentQueueFamily(),
                    desc)) {
                NOVA_LOG_ERROR("Failed to create swapchain");
                return false;
            }
            if (!m_VKSwapchain.InitRenderTargets(m_MemoryAllocator)) {
                NOVA_LOG_ERROR("Failed to create swapchain render targets");
                return false;
            }
        } else if (desc.m_EnableSwapchain) {
            NOVA_LOG_WARN("Swapchain requested but no surface is available; skipping swapchain creation.");
        }

        // Frames-in-flight is only final once the swapchain has clamped it, so the pool is
        // initialized here rather than earlier (it needs an accurate frame count to size buffers).
        m_GpuBuffers.Init(m_VKDevice.GetPhysicalDevice(), &m_MemoryAllocator, std::max(1u, GetFramesInFlight()));

        m_FrameActive = false;
        NOVA_LOG_INFO("Vulkan renderer core created.");
        return true;
    }

    void VK_Renderer::Destroy() {
        NOVA_LOG_INFO("Destroying Vulkan renderer...");

        if (m_VKDevice.GetDevice() != VK_NULL_HANDLE)
            vkDeviceWaitIdle(m_VKDevice.GetDevice());

        // Unregister ImGui textures before shutting down the ImGui Vulkan backend
        // (RemoveTexture needs the backend + descriptor pool still alive).
        if (auto* vkGraph = GetVKRenderGraph())
            vkGraph->ReleaseImGuiTextures();
        ClearTextureCache();

        auto& imguiLayer = Nova::Core::Application::Get().GetImGuiLayer();
        imguiLayer.DestroyImGuiBackend(GraphicsAPI::Vulkan);

        ClearMeshCache();

        m_RenderGraph.reset();

        m_GpuBuffers.DestroyAll();
        m_VKSwapchain.Destroy();
        m_MemoryAllocator.Destroy();
        m_VKDevice.Destroy();
        m_VKInstance.Destroy();

        m_FrameActive = false;
        NOVA_LOG_INFO("Vulkan renderer destroyed.");
    }

    RHI::RHI_GpuBufferHandle VK_Renderer::CreateConstantBuffer(const RHI::RHI_GpuBufferDesc& desc) {
        return m_GpuBuffers.Create(RHI::RHI_ResourceKind::ConstantBuffer, desc);
    }

    RHI::RHI_GpuBufferHandle VK_Renderer::CreateStructuredBuffer(const RHI::RHI_GpuBufferDesc& desc) {
        return m_GpuBuffers.Create(RHI::RHI_ResourceKind::StructuredBuffer, desc);
    }

    RHI::RHI_GpuBufferHandle VK_Renderer::CreateRWStructuredBuffer(const RHI::RHI_GpuBufferDesc& desc) {
        return m_GpuBuffers.Create(RHI::RHI_ResourceKind::RWStructuredBuffer, desc);
    }

    void VK_Renderer::DestroyGpuBuffer(RHI::RHI_GpuBufferHandle handle) {
        m_GpuBuffers.Destroy(handle);
    }

    void VK_Renderer::UpdateGpuBuffer(RHI::RHI_GpuBufferHandle handle, const void* data, size_t size, uint32_t elementIndex) {
        m_GpuBuffers.Update(handle, data, size, elementIndex, GetCurrentFrameInFlight());
    }

    uint32_t VK_Renderer::GetGpuBufferElementCount(RHI::RHI_GpuBufferHandle handle) const {
        return m_GpuBuffers.GetElementCount(handle);
    }

    bool VK_Renderer::ResizeGpuBuffer(RHI::RHI_GpuBufferHandle handle, uint32_t elementCount) {
        const uint32_t current = m_GpuBuffers.GetElementCount(handle);
        if (current == 0 || elementCount == 0)
            return false;
        if (current == elementCount)
            return true;
        if (m_PassesRecorded) {
            NOVA_LOG_WARN("VK_Renderer::ResizeGpuBuffer - refused: this frame's passes are already recorded (resize before RenderFrame)");
            return false;
        }

        // Frames in flight may still read the old VkBuffer, and descriptor sets referencing it get rewritten.
        CheckVkResult(vkDeviceWaitIdle(m_VKDevice.GetDevice()));
        if (!m_GpuBuffers.Resize(handle, elementCount))
            return false;

        if (auto* vkGraph = GetVKRenderGraph())
            vkGraph->OnGpuBufferResized(handle);
        return true;
    }

    RHI::RHI_BufferBinding VK_Renderer::ResolveGpuBufferBinding(RHI::RHI_GpuBufferHandle handle, uint32_t elementIndex) const {
        return m_GpuBuffers.ResolveBinding(handle, elementIndex, GetCurrentFrameInFlight());
    }

    void VK_Renderer::SetRenderGraph(std::unique_ptr<RHI::IRenderGraph> graph) {
        if (auto* vkGraph = GetVKRenderGraph())
            vkGraph->Destroy();

        m_RenderGraph = std::move(graph);
        if (!m_RenderGraph) return;

        auto* vkGraph = dynamic_cast<VK_RenderGraph*>(m_RenderGraph.get());
        if (!vkGraph) {
            NOVA_LOG_ERROR("VK_Renderer::SetRenderGraph - render graph is not a Vulkan implementation");
            m_RenderGraph.reset();
            return;
        }

        if (!vkGraph->Create(*this)) {
            NOVA_LOG_ERROR("VK_Renderer::SetRenderGraph - failed to compile render graph");
            m_RenderGraph.reset();
        }
    }

    void VK_Renderer::Update(float dt) {
        if (m_RenderGraph)
            m_RenderGraph->ReloadChangedShaders();
        (void)dt;
    }

    bool VK_Renderer::Resize(int w, int h) {
        if (w <= 0 || h <= 0)
            return true;

        if (auto* vkGraph = GetVKRenderGraph())
            return vkGraph->Resize(static_cast<uint32_t>(w), static_cast<uint32_t>(h));

        return true;
    }

    void VK_Renderer::BeginFrame() {
        NOVA_PROFILE_SCOPE_N("VK_Renderer::BeginFrame");

        m_FrameActive = false;
        m_PassesRecorded = false;

        auto& imguiLayer = Nova::Core::Application::Get().GetImGuiLayer();
        imguiLayer.SetVulkanCommandBuffer(VK_NULL_HANDLE);
        imguiLayer.SetVulkanBeforeRenderCallback({});

        if (!m_RenderGraph) {
            WarnIfNoRenderGraph("BeginFrame skipped");
            return;
        }

        auto* vkGraph = GetVKRenderGraph();
        if (!vkGraph) {
            WarnIfNoRenderGraph("BeginFrame skipped");
            return;
        }

        if (SDL_GetWindowFlags(m_SwapchainDesc.m_Window) & SDL_WINDOW_MINIMIZED)
            return;

        if (m_FramebufferResized) {
            m_FramebufferResized = false;
            if (!m_VKSwapchain.RecreateSwapchain())
                return;
        }

        const uint32_t frameIndex = m_VKSwapchain.GetCurrentFrame();
        auto& fs = m_VKSwapchain.GetFrameSync()[frameIndex];

        CheckVkResult(vkWaitForFences(m_VKDevice.GetDevice(), 1, &fs.m_InFlightFence, VK_TRUE, UINT64_MAX));

        uint32_t imageIndex = 0;
        VkResult acquireRes = vkAcquireNextImageKHR(
            m_VKDevice.GetDevice(),
            m_VKSwapchain.GetSwapchain(),
            UINT64_MAX,
            fs.m_ImageAvailableSemaphore,
            VK_NULL_HANDLE,
            &imageIndex);

        if (acquireRes == VK_ERROR_OUT_OF_DATE_KHR) {
            m_FramebufferResized = true;
            return;
        }
        if (acquireRes != VK_SUCCESS && acquireRes != VK_SUBOPTIMAL_KHR) {
            NOVA_LOG_ERROR("vkAcquireNextImageKHR failed");
            return;
        }

        m_VKSwapchain.SetAcquiredImageIndex(imageIndex);

        auto& imagesInFlight = m_VKSwapchain.GetImagesInFlight();
        if (imagesInFlight[imageIndex] != VK_NULL_HANDLE)
            CheckVkResult(vkWaitForFences(m_VKDevice.GetDevice(), 1, &imagesInFlight[imageIndex], VK_TRUE, UINT64_MAX));
        imagesInFlight[imageIndex] = fs.m_InFlightFence;

        VkCommandBuffer cmd = m_VKSwapchain.GetCommandBuffers()[imageIndex];
        CheckVkResult(vkResetCommandBuffer(cmd, 0));

        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        CheckVkResult(vkBeginCommandBuffer(cmd, &beginInfo));

        imguiLayer.SetVulkanCommandBuffer(cmd);
        imguiLayer.SetVulkanBeforeRenderCallback([this]() {
            if (auto* vkGraph = GetVKRenderGraph())
                vkGraph->ExecutePresentPasses();
        });

        m_FrameActive = true;
        m_RenderGraph->OnBeginFrame();
    }

    void VK_Renderer::RenderFrame() {
        NOVA_PROFILE_SCOPE_N("VK_Renderer::RenderFrame");

        if (!m_FrameActive || !m_RenderGraph) return;
        m_PassesRecorded = true;
        if (auto* vkGraph = GetVKRenderGraph())
            vkGraph->ExecuteScenePasses();
    }

    void VK_Renderer::Draw(const RHI::RHI_DrawCommand& cmd) {
        if (!m_FrameActive || !cmd.m_Mesh) return;

        auto vkMesh = std::static_pointer_cast<VK_Mesh>(GetOrUploadMesh(cmd.m_Mesh));
        if (!vkMesh) return;

        VkCommandBuffer vkCmd = GetCurrentCommandBuffer();
        vkMesh->SetCommandBuffer(vkCmd);
        vkMesh->Bind();
        vkCmdDraw(vkCmd, cmd.m_VertexCount, cmd.m_InstanceCount, cmd.m_FirstVertex, cmd.m_FirstInstance);
    }

    void VK_Renderer::DrawIndexed(const RHI::RHI_DrawIndexedCommand& cmd) {
        if (!m_FrameActive || !cmd.m_Mesh) return;

        auto vkMesh = std::static_pointer_cast<VK_Mesh>(GetOrUploadMesh(cmd.m_Mesh));
        if (!vkMesh) return;

        if (cmd.m_IndexType != RHI::RHI_IndexType::UInt32) {
            NOVA_LOG_WARN("VK_Renderer::DrawIndexed currently supports only UInt32 index buffers.");
            return;
        }

        VkCommandBuffer vkCmd = GetCurrentCommandBuffer();
        vkMesh->SetCommandBuffer(vkCmd);
        vkMesh->Bind();
        vkCmdDrawIndexed(vkCmd, cmd.m_IndexCount, cmd.m_InstanceCount, cmd.m_FirstIndex, cmd.m_VertexOffset, cmd.m_FirstInstance);
    }

    void* VK_Renderer::GetTextureImGuiID(RHI::RHI_TextureHandle handle) const {
        if (m_RenderGraph)
            return m_RenderGraph->GetTextureImGuiID(handle);
        return nullptr;
    }

    void* VK_Renderer::GetTextureImGuiID(const std::shared_ptr<RHI::RHI_Texture>& texture) const {
        if (!texture)
            return nullptr;
        // Resolve through cache so callers can pass either the CPU or GPU shared_ptr.
        auto it = m_TextureCache.find(texture.get());
        if (it != m_TextureCache.end() && it->second)
            return it->second->GetImGuiID();
        return texture->GetImGuiID();
    }

    void VK_Renderer::EndFrame() {
        NOVA_PROFILE_SCOPE_N("VK_Renderer::EndFrame");

        m_PassesRecorded = false;
        auto& imguiLayer = Nova::Core::Application::Get().GetImGuiLayer();

        if (!m_FrameActive) {
            // Still pump secondary viewports (own swapchains) when the main frame
            // was skipped (e.g. acquire failure); scene texture may be stale.
            imguiLayer.RenderPlatformWindows();
            return;
        }

        imguiLayer.SetVulkanCommandBuffer(VK_NULL_HANDLE);
        imguiLayer.SetVulkanBeforeRenderCallback({});

        if (m_RenderGraph)
            m_RenderGraph->OnEndFrame();

        const uint32_t frameIndex = m_VKSwapchain.GetCurrentFrame();
        auto& fs = m_VKSwapchain.GetFrameSync()[frameIndex];
        const uint32_t imageIndex = m_VKSwapchain.GetAcquiredImageIndex();
        VkCommandBuffer cmd = m_VKSwapchain.GetCommandBuffers()[imageIndex];

        CheckVkResult(vkEndCommandBuffer(cmd));

        CheckVkResult(vkResetFences(m_VKDevice.GetDevice(), 1, &fs.m_InFlightFence));

        VkSemaphore waitSemaphores[] = { fs.m_ImageAvailableSemaphore };
        VkPipelineStageFlags waitStages[] = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };
        VkSemaphore renderFinishedSemaphore = m_VKSwapchain.GetRenderFinishedSemaphore(imageIndex);
        VkSemaphore signalSemaphores[] = { renderFinishedSemaphore };

        // Submit the main CB without the frame fence first. Secondary ImGui viewports
        // submit afterwards on the same queue; an empty follow-up submit arms the fence
        // so it covers that work too (avoids destroying buffers still referenced by
        // in-flight secondary command buffers).
        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = waitSemaphores;
        submitInfo.pWaitDstStageMask = waitStages;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmd;
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = signalSemaphores;

        CheckVkResult(vkQueueSubmit(m_VKDevice.GetGraphicsQueue(), 1, &submitInfo, VK_NULL_HANDLE));

        imguiLayer.RenderPlatformWindows();

        VkSubmitInfo fenceSubmit{};
        fenceSubmit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        CheckVkResult(vkQueueSubmit(m_VKDevice.GetGraphicsQueue(), 1, &fenceSubmit, fs.m_InFlightFence));

        VkSwapchainKHR swapchains[] = { m_VKSwapchain.GetSwapchain() };
        VkPresentInfoKHR presentInfo{};
        presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = signalSemaphores;
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = swapchains;
        presentInfo.pImageIndices = &imageIndex;

        VkResult presentRes = vkQueuePresentKHR(m_VKDevice.GetPresentQueue(), &presentInfo);
        if (presentRes == VK_ERROR_OUT_OF_DATE_KHR || presentRes == VK_SUBOPTIMAL_KHR)
            m_FramebufferResized = true;
        else if (presentRes != VK_SUCCESS)
            NOVA_LOG_ERROR("vkQueuePresentKHR failed");

        m_FrameActive = false;
        m_VKSwapchain.AdvanceFrame();
    }

    std::shared_ptr<RHI::RHI_Mesh> VK_Renderer::GetOrUploadMesh(const std::shared_ptr<RHI::RHI_Mesh>& cpuMesh) {
        NOVA_ASSERT_MSG(cpuMesh, "VK_Renderer::GetOrUploadMesh received a null mesh.");
        if (!cpuMesh) return nullptr;

        auto it = m_MeshCache.find(cpuMesh.get());
        if (it != m_MeshCache.end())
            return it->second;

        auto vkMesh = std::make_shared<VK_Mesh>(*cpuMesh);
        vkMesh->Init(
            &m_MemoryAllocator,
            m_VKDevice.GetDevice(),
            m_VKSwapchain.GetCommandPool(),
            m_VKDevice.GetGraphicsQueue());
        vkMesh->Upload(*cpuMesh);

        m_MeshCache[cpuMesh.get()] = vkMesh;
        return vkMesh;
    }

    std::shared_ptr<RHI::RHI_Texture> VK_Renderer::GetOrUploadTexture(const std::shared_ptr<RHI::RHI_Texture>& cpuTexture) {
        NOVA_ASSERT_MSG(cpuTexture, "VK_Renderer::GetOrUploadTexture received a null texture.");
        if (!cpuTexture) return nullptr;

        auto it = m_TextureCache.find(cpuTexture.get());
        if (it != m_TextureCache.end())
            return it->second;

        auto vkTexture = std::make_shared<VK_Texture>(*cpuTexture);
        vkTexture->Init(
            &m_MemoryAllocator,
            m_VKDevice.GetDevice(),
            m_VKSwapchain.GetCommandPool(),
            m_VKDevice.GetGraphicsQueue());
        vkTexture->Upload(*cpuTexture);

        m_TextureCache[cpuTexture.get()] = vkTexture;
        return vkTexture;
    }

} // namespace Nova::Core::Renderer::Backends::Vulkan