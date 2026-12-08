#ifndef SCENERENDERBATCHES_H
#define SCENERENDERBATCHES_H

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Api.h"
#include "Core/UUID.h"
#include "Renderer/RHI/RHI_Mesh.h"
#include "Renderer/RHI/RHI_RenderGraphTypes.h"
#include "Renderer/RHI/RHI_ShaderUniforms.h"

namespace Nova::Core::Scene {
	class Scene;
}

namespace Nova::Core::Renderer {

	/** Contiguous run of instances sharing one mesh (one instanced draw call). */
	struct NOVA_API SceneInstanceBatch {
		UUID m_MeshID = kInvalidUUID;
		std::shared_ptr<RHI::RHI_Mesh> m_Mesh;
		uint32_t m_FirstInstance = 0; // element of `nova.instances`
		uint32_t m_InstanceCount = 0;
	};

	/**
	 * Result of BuildRenderBatches: GPU instance list, deduplicated materials, and
	 * per-mesh draw batches. Upload `m_Instances` / `m_Materials` then DrawIndexed each batch.
	 */
	struct NOVA_API SceneRenderBatches {
		std::vector<RHI::InstanceGPU> m_Instances;
		std::vector<RHI::MaterialGPU> m_Materials;
		std::vector<SceneInstanceBatch> m_Batches;
	};

	/**
	 * Group entities with MeshRendererComponent + MeshComponent by mesh AssetID for GPU instancing.
	 * Deduplicates MaterialGPU into `m_Materials`; each InstanceGPU stores an index into that table.
	 * Batches are contiguous in `m_Instances` starting at `firstInstance`.
	 */
	NOVA_API SceneRenderBatches BuildRenderBatches(const Scene::Scene& scene, uint32_t firstInstance = 0);

	/** Bind `shader` and issue one instanced DrawIndexed per batch. No-op for an invalid shader. */
	NOVA_API void DrawInstanceBatches(
		RHI::IPassContext& ctx,
		RHI::RHI_ShaderHandle shader,
		std::span<const SceneInstanceBatch> batches,
		RHI::RHI_PrimitiveTopology topology = RHI::RHI_PrimitiveTopology::Triangles);

} // namespace Nova::Core::Renderer

#endif // SCENERENDERBATCHES_H