#include "Scene/SceneQueries.h"

#include <algorithm>

#include "Asset/AssetManager.h"
#include "Scene/Components/MeshComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Scene.h"

namespace Nova::Core::Scene {

	Math::Ray ScreenPointToRay(const Math::Camera& camera, float u, float v) {
		const float ndcX = u * 2.0f - 1.0f;
		const float ndcY = v * 2.0f - 1.0f;

		const glm::mat4 invViewProj = glm::inverse(camera.GetProjectionMatrix() * camera.GetViewMatrix());

		auto unproject = [&](float ndcZ) {
			glm::vec4 world = invViewProj * glm::vec4(ndcX, ndcY, ndcZ, 1.0f);
			world /= world.w;
			return glm::vec3(world);
		};

		// Depth [0,1] (RH_ZO): near = 0, far = 1.
		const glm::vec3 nearPoint = unproject(0.0f);
		const glm::vec3 farPoint = unproject(1.0f);
		return Math::Ray(nearPoint, farPoint - nearPoint);
	}

	bool Raycast(const Scene& scene, const Math::Ray& worldRay, RaycastHit& outHit, float maxDistance) {
		const auto& registry = scene.GetRegistry();
		auto view = registry.view<const Components::TransformComponent, const Components::MeshComponent>();

		bool anyHit = false;
		float closestDistance = maxDistance;
		RaycastHit best{};

		for (auto entity : view) {
			const auto& mc = view.get<const Components::MeshComponent>(entity);

			auto meshAsset = Asset::AssetManager::Get().GetAsset(mc.m_Mesh);
			if (!mc.m_AABBTree.IsBuilt() || !meshAsset || !meshAsset->IsLoaded())
				continue;

			auto cpuMesh = meshAsset->GetCPUMesh();
			if (!cpuMesh)
				continue;

			const glm::mat4 model = scene.GetWorldTransform(entity);
			const glm::mat4 invModel = glm::inverse(model);

			// Transform the ray into local mesh space (direction may be non-unit under non-uniform scale).
			const glm::vec3 localOrigin = glm::vec3(invModel * glm::vec4(worldRay.m_Origin, 1.0f));
			const glm::vec3 localDir = glm::vec3(invModel * glm::vec4(worldRay.m_Direction, 0.0f));
			const float localDirLength = glm::length(localDir);
			if (localDirLength < 1e-8f)
				continue;

			const Math::Ray localRay(localOrigin, localDir / localDirLength);

			Math::AABBTreeHit localHit{};
			const float localMaxT = closestDistance * localDirLength;
			if (!mc.m_AABBTree.Raycast(
					localRay,
					cpuMesh->GetVertices(), cpuMesh->GetVertexCount(),
					cpuMesh->GetIndices(), cpuMesh->GetIndexCount(),
					localHit, localMaxT)) {
				continue;
			}

			const glm::vec3 worldPoint = glm::vec3(model * glm::vec4(localHit.m_Point, 1.0f));
			const float worldDistance = glm::dot(worldPoint - worldRay.m_Origin, worldRay.m_Direction);
			if (worldDistance < 0.0f || worldDistance >= closestDistance)
				continue;

			const glm::mat3 normalMatrix = glm::transpose(glm::mat3(invModel));
			glm::vec3 worldNormal = glm::normalize(normalMatrix * localHit.m_Normal);

			closestDistance = worldDistance;
			best.m_Entity = entity;
			best.m_Distance = worldDistance;
			best.m_Point = worldPoint;
			best.m_Normal = worldNormal;
			best.m_TriangleIndex = localHit.m_TriangleIndex;
			anyHit = true;
		}

		if (!anyHit)
			return false;

		outHit = best;
		return true;
	}

	entt::entity PickEntity(const Scene& scene, const Math::Camera& camera, float u, float v) {
		const Math::Ray ray = ScreenPointToRay(camera, std::clamp(u, 0.0f, 1.0f), std::clamp(v, 0.0f, 1.0f));
		RaycastHit hit{};
		return Raycast(scene, ray, hit) ? hit.m_Entity : entt::null;
	}

	bool ComputeEntityWorldAABB(const Scene& scene, entt::entity entity, Math::AABB& outBounds) {
		const auto& registry = scene.GetRegistry();
		const auto* mc = registry.try_get<Components::MeshComponent>(entity);
		if (!registry.all_of<Components::TransformComponent>(entity) || !mc || !mc->m_AABBTree.IsBuilt())
			return false;

		const auto& nodes = mc->m_AABBTree.GetNodes();
		if (nodes.empty())
			return false;

		outBounds = Math::TransformAABB(nodes.front().m_Bounds, scene.GetWorldTransform(entity));
		return true;
	}

} // namespace Nova::Core::Scene
