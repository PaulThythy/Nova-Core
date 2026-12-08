#ifndef SCENEQUERIES_H
#define SCENEQUERIES_H

#include <cfloat>
#include <cstdint>

#include <entt/entt.hpp>
#include <glm/glm.hpp>

#include "Api.h"
#include "Math/AABB.h"
#include "Math/Camera.h"
#include "Math/Ray.h"

namespace Nova::Core::Scene {

	class Scene;

	struct NOVA_API RaycastHit {
		entt::entity m_Entity{ entt::null };
		float m_Distance = 0.0f;
		glm::vec3 m_Point{ 0.0f };
		glm::vec3 m_Normal{ 0.0f };
		uint32_t m_TriangleIndex = 0;
	};

	/**
	 * Build a world-space ray from viewport UV coordinates.
	 * u/v in [0,1]: (0,0) = top-left of the viewport image, (1,1) = bottom-right
	 * (matches ImGui / Vulkan framebuffer orientation with Nova's Y-flipped projection).
	 */
	NOVA_API Math::Ray ScreenPointToRay(const Math::Camera& camera, float u, float v);

	/**
	 * Closest hit against entities that have TransformComponent + MeshComponent
	 * (uses the CPU AABBTree + triangle tests in local mesh space).
	 */
	NOVA_API bool Raycast(const Scene& scene, const Math::Ray& ray, RaycastHit& outHit, float maxDistance = FLT_MAX);

	/** Closest entity under viewport UV (see ScreenPointToRay), or entt::null. */
	NOVA_API entt::entity PickEntity(const Scene& scene, const Math::Camera& camera, float u, float v);

	/** World-space bounds of an entity's mesh (root node of its AABBTree). False when it has none. */
	NOVA_API bool ComputeEntityWorldAABB(const Scene& scene, entt::entity entity, Math::AABB& outBounds);

} // namespace Nova::Core::Scene

#endif // SCENEQUERIES_H