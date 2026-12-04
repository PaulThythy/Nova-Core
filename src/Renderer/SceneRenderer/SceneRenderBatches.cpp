#include "Renderer/SceneRenderer/SceneRenderBatches.h"

#include <algorithm>
#include <cstring>
#include <unordered_map>

#include "Asset/AssetManager.h"
#include "Renderer/RHI/RHI_Renderer.h"
#include "Scene/Components/MeshComponent.h"
#include "Scene/Components/MeshRendererComponent.h"
#include "Scene/Scene.h"

namespace Nova::Core::Renderer {

	namespace {

		size_t HashMaterial(const RHI::MaterialGPU& material) {
			const auto* bytes = reinterpret_cast<const uint8_t*>(&material);
			size_t hash = 14695981039346656037ull;
			for (size_t i = 0; i < sizeof(RHI::MaterialGPU); ++i) {
				hash ^= static_cast<size_t>(bytes[i]);
				hash *= 1099511628211ull;
			}
			return hash;
		}

		uint32_t FindOrAddMaterial(
			std::vector<RHI::MaterialGPU>& materials,
			std::unordered_map<size_t, std::vector<uint32_t>>& byHash,
			const RHI::MaterialGPU& material)
		{
			const size_t hash = HashMaterial(material);
			auto& bucket = byHash[hash];
			for (uint32_t index : bucket) {
				if (std::memcmp(&materials[index], &material, sizeof(RHI::MaterialGPU)) == 0)
					return index;
			}
			const uint32_t index = static_cast<uint32_t>(materials.size());
			materials.push_back(material);
			bucket.push_back(index);
			return index;
		}

	} // namespace

	SceneRenderBatches BuildRenderBatches(const Scene::Scene& scene, uint32_t firstInstance) {
		using namespace Nova::Core::Scene::Components;

		SceneRenderBatches out;

		const auto& registry = scene.GetRegistry();
		auto view = registry.view<const MeshRendererComponent, const MeshComponent>();

		std::unordered_map<UUID, uint32_t> batchByMesh;
		std::unordered_map<size_t, std::vector<uint32_t>> materialsByHash;
		std::vector<uint32_t> instanceBatch;
		uint32_t lastBatch = 0;

		for (auto entity : view) {
			const auto& mrc = view.get<const MeshRendererComponent>(entity);
			const auto& mc = view.get<const MeshComponent>(entity);
			auto meshAsset = Asset::AssetManager::Get().GetAsset(mc.m_Mesh);
			if (!meshAsset || !meshAsset->IsLoaded())
				continue;

			auto cpuMesh = meshAsset->GetCPUMesh();
			if (!cpuMesh)
				continue;

			const UUID meshID = mc.m_Mesh.GetUUID();
			const uint32_t matIndex = FindOrAddMaterial(out.m_Materials, materialsByHash, mrc.m_Material);

			if (out.m_Batches.empty() || out.m_Batches[lastBatch].m_MeshID != meshID) {
				const auto [it, inserted] = batchByMesh.try_emplace(meshID, static_cast<uint32_t>(out.m_Batches.size()));
				if (inserted)
					out.m_Batches.push_back({ meshID, cpuMesh, 0, 0 });
				lastBatch = it->second;
			}
			++out.m_Batches[lastBatch].m_InstanceCount;

			RHI::InstanceGPU& instance = out.m_Instances.emplace_back();
			instance.m_Model = scene.GetWorldTransform(entity);
			instance.m_MaterialIndex = matIndex;
			instanceBatch.push_back(lastBatch);
		}

		uint32_t offset = firstInstance;
		for (auto& batch : out.m_Batches) {
			batch.m_FirstInstance = offset;
			offset += batch.m_InstanceCount;
		}

		if (std::is_sorted(instanceBatch.begin(), instanceBatch.end()))
			return out;

		std::vector<uint32_t> cursors(out.m_Batches.size());
		for (size_t b = 0; b < out.m_Batches.size(); ++b)
			cursors[b] = out.m_Batches[b].m_FirstInstance - firstInstance;

		std::vector<RHI::InstanceGPU> scratchInstances(out.m_Instances.size());
		for (size_t i = 0; i < out.m_Instances.size(); ++i) {
			const uint32_t dst = cursors[instanceBatch[i]]++;
			scratchInstances[dst] = out.m_Instances[i];
		}
		out.m_Instances.swap(scratchInstances);
		return out;
	}

	void DrawInstanceBatches(
		RHI::IPassContext& ctx,
		RHI::RHI_ShaderHandle shader,
		std::span<const SceneInstanceBatch> batches,
		RHI::RHI_PrimitiveTopology topology)
	{
		if (!shader.IsValid() || batches.empty())
			return;

		ctx.BindShader(shader);
		for (const auto& batch : batches) {
			if (!batch.m_Mesh || batch.m_InstanceCount == 0)
				continue;

			RHI::RHI_DrawIndexedCommand cmd{};
			cmd.m_Mesh = batch.m_Mesh;
			cmd.m_Topology = topology;
			cmd.m_IndexType = RHI::RHI_IndexType::UInt32;
			cmd.m_IndexCount = batch.m_Mesh->GetIndexCount();
			cmd.m_InstanceCount = batch.m_InstanceCount;
			cmd.m_FirstInstance = batch.m_FirstInstance;
			ctx.DrawIndexed(cmd);
		}
	}

} // namespace Nova::Core::Renderer
