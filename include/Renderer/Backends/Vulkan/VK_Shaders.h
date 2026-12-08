#ifndef VK_SHADERS_H
#define VK_SHADERS_H

#include <volk.h>
#include <vector>
#include <utility>
#include <cstdint>
#include <glm/glm.hpp>

#include "Api.h"
#include "Core/Buffer.h"
#include "Renderer/RHI/RHI_Shaders.h"
#include "Renderer/RHI/RHI_ShaderUniforms.h"

namespace Nova::Core::Renderer::Backends::Vulkan {

    class VK_Renderer;

    /** Single shader module (vertex or fragment). Used internally to build pipelines. */
    class NOVA_API VK_ShaderModule {
    public:
        VK_ShaderModule() = default;
        ~VK_ShaderModule() { Destroy(); }

        VK_ShaderModule(const VK_ShaderModule&) = delete;
        VK_ShaderModule& operator=(const VK_ShaderModule&) = delete;

        VK_ShaderModule(VK_ShaderModule&& other) noexcept { MoveFrom(other); }
        VK_ShaderModule& operator=(VK_ShaderModule&& other) noexcept {
            if (this != &other) {
                Destroy();
                MoveFrom(other);
            }
            return *this;
        }

        bool Create(VkDevice device, const Nova::Core::Buffer& spirvBytes);
        void Destroy();

        VkShaderModule GetModule() const { return m_Module; }
        bool IsValid() const { return m_Module != VK_NULL_HANDLE; }

    private:
        void MoveFrom(VK_ShaderModule& other) noexcept {
            m_Device = other.m_Device;
            m_Module = other.m_Module;
            other.m_Device = VK_NULL_HANDLE;
            other.m_Module = VK_NULL_HANDLE;
        }

        VkDevice m_Device = VK_NULL_HANDLE;
        VkShaderModule m_Module = VK_NULL_HANDLE;
    };

    /** Vulkan pipeline + layout wrapper; derives from IShaders for SetParameter / ApplyParameters. */
    class NOVA_API VK_Shaders final : public RHI::IShaders {
    public:
        VK_Shaders() = default;
        ~VK_Shaders() override = default;

        /** Set pipeline and layout (owned by swapchain/renderer). Call after pipeline creation. */
        void SetPipeline(VkPipeline pipeline, VkPipelineLayout layout,
                         VkPipelineBindPoint bindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS);

        /**
         * Engine `ConstantBuffer<T>` handles (`ParameterBlock<NovaEngine> nova;`:
         * scene.uniforms / material / scene.lights / instances / materials)
         * + the descriptor sets to bind. `FrameUniforms` is pushed via vkCmdPushConstants (not a buffer).
         * `descriptorSets` lists every descriptor set allocated for the pipeline as (set index, set) pairs;
         * the set indices and bindings come from Slang reflection.
         * Per-frame/per-draw regions are resolved lazily every `ApplyParameters` call through `renderer`'s
         * GPU buffer pool — this class stores no buffer/stride/offset bookkeeping of its own.
         */
        void SetEngineBuffers(VK_Renderer* renderer, const RHI::RHI_EngineParameterBlock& engine, 
            const std::vector<std::pair<uint32_t, VkDescriptorSet>>& descriptorSets);

        void Bind(void* apiContext = nullptr) override;
        void ApplyParameters(void* apiContext = nullptr) override;
        void* GetNativeHandle() const override;

        /**
         * Update a single (set, binding) in one of the pipeline's descriptor sets.
         * This is a low-level helper used by RHI_ShaderResourceSet; the (set, binding) is whatever
         * Slang reflection assigned to the resource.
         */
        void WriteDescriptor(uint32_t set, uint32_t binding, VkDescriptorType type,
            const VkDescriptorBufferInfo* bufferInfo,
            const VkDescriptorImageInfo* imageInfo);

        bool BindSampledTexture(
            const std::string& textureName,
            const std::string& samplerName,
            uint64_t imageView,
            uint64_t sampler,
            uint32_t imageLayout = 0) override;

        VkPipeline GetPipeline() const { return m_Pipeline; }
        VkPipelineLayout GetPipelineLayout() const { return m_PipelineLayout; }
        bool IsValid() const { return m_Pipeline != VK_NULL_HANDLE && m_PipelineLayout != VK_NULL_HANDLE; }

    private:
        bool ApplyResourceBinding(const RHI::RHI_BindingInfo& info, const RHI::RHI_ResourceBinding& value) override;

        /** Bind all descriptor sets, supplying dynamic offsets in reflection (set, binding) order. */
        void BindDescriptorSets(VkCommandBuffer cmd,
            VkDeviceSize sceneDynamicOffset,
            VkDeviceSize materialDynamicOffset,
            VkDeviceSize lightsDynamicOffset,
            VkDeviceSize instancesDynamicOffset, VkDeviceSize materialsDynamicOffset);
        /** Resolve the descriptor set allocated for a given reflection set index (VK_NULL_HANDLE if none). */
        VkDescriptorSet FindDescriptorSet(uint32_t set) const;
        VkDevice GetDevice() const;

        VkPipeline m_Pipeline = VK_NULL_HANDLE;
        VkPipelineLayout m_PipelineLayout = VK_NULL_HANDLE;
        VkPipelineBindPoint m_BindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;

        VK_Renderer* m_Renderer = nullptr;
        RHI::RHI_EngineParameterBlock m_Engine{};
        // All descriptor sets allocated for this pipeline, as (reflection set index, set) pairs.
        std::vector<std::pair<uint32_t, VkDescriptorSet>> m_DescriptorSets;
    };

} // namespace Nova::Core::Renderer::Backends::Vulkan

#endif // VK_SHADERS_H