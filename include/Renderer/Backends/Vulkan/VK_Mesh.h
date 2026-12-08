#ifndef VK_MESH_H
#define VK_MESH_H

#include <volk.h>
#include "Api.h"
#include "Renderer/RHI/RHI_Mesh.h"
#include "Renderer/Backends/Vulkan/VK_MemoryAllocator.h"

namespace Nova::Core::Renderer::Backends::Vulkan {

	struct NOVA_API VK_Mesh : public Renderer::RHI::RHI_Mesh {
		
		VK_Mesh() = default;
		explicit VK_Mesh(const Renderer::RHI::RHI_Mesh& mesh);
		~VK_Mesh() override;

		bool Init(VK_MemoryAllocator* allocator, VkDevice device, VkCommandPool commandPool, VkQueue graphicsQueue) {
			m_Allocator = allocator;
			m_Device = device;
			m_CommandPool = commandPool;
			m_GraphicsQueue = graphicsQueue;
			return m_Allocator != nullptr && m_Device != VK_NULL_HANDLE;
		}

		void Upload(const Renderer::RHI::RHI_Mesh& mesh) override;
		void Release() override;

		void Bind()   const override;
		void Unbind() const override; // no-op
		void Draw()   const override;

		VkBuffer GetGpuVertexBuffer() const { return m_GpuVertexBuffer.buffer; }
		VkBuffer GetGpuIndexBuffer()  const { return m_GpuIndexBuffer.buffer; }
		int      GetIndexCount()   const { return m_IndexCount; }

		void SetCommandBuffer(VkCommandBuffer cmd) { m_ActiveCmd = cmd; }

		VK_MemoryAllocator* m_Allocator = nullptr;
		VkDevice         m_Device = VK_NULL_HANDLE;
		VkCommandPool    m_CommandPool = VK_NULL_HANDLE;
		VkQueue          m_GraphicsQueue = VK_NULL_HANDLE;

		//TODO maybe not 1 index and vertex buffer per mesh ? 
		//should depend on the mesh type and the usage of the mesh (static, dynamic, instanced, etc.) ?
		VK_BufferAllocation m_GpuVertexBuffer{};
		VK_BufferAllocation m_GpuIndexBuffer{};

		int m_IndexCount = 0;

		mutable VkCommandBuffer m_ActiveCmd = VK_NULL_HANDLE;

		bool CopyBuffer(VkBuffer src, VkBuffer dst, VkDeviceSize size) const;
	
	};

} // namespace Nova::Core::Renderer::Backends::Vulkan

#endif // VK_MESH_H