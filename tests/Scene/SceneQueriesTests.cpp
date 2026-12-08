#include "Asset/AssetManager.h"
#include "Asset/Assets/MeshAsset.h"
#include "Math/Camera.h"
#include "Renderer/SceneRenderer/SceneRenderBatches.h"
#include "Scene/Components/MeshComponent.h"
#include "Scene/Components/MeshRendererComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Scene.h"
#include "Scene/SceneQueries.h"
#include "TestHelpers.h"

using namespace Nova::Core::Scene::Components;
using Nova::Core::Asset::AssetManager;
using Nova::Core::Asset::Assets::MeshAsset;
using Nova::Core::Asset::Assets::MeshAssetDesc;
using Nova::Core::Scene::Scene;
using Nova::Tests::ApproxEqual;

namespace {

    entt::entity AddPrimitive(Scene& scene, const char* name, const char* uri, const glm::vec3& position,
                              const glm::vec3& color = glm::vec3(1.0f)) {
        auto mesh = AssetManager::Get().Acquire<MeshAsset>(uri, MeshAssetDesc{ .m_AABBTreeDepth = 1 });
        REQUIRE(AssetManager::Get().Load(mesh));

        auto& registry = scene.GetRegistry();
        const entt::entity entity = scene.CreateEntity(name);
        registry.emplace<TransformComponent>(entity, position);
        Nova::Core::Renderer::RHI::MaterialGPU material{};
        material.m_BaseColor = color;
        registry.emplace<MeshRendererComponent>(entity, material);
        registry.emplace<MeshComponent>(entity, mesh);
        return entity;
    }

    // Looks down -Z from z = 10, so screen center hits whatever sits on the Z axis.
    Nova::Core::Math::Camera FrontCamera() {
        return Nova::Core::Math::Camera({ 0.0f, 0.0f, 10.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f },
            45.0f, 1.0f, 0.1f, 100.0f);
    }

} // namespace

TEST_SUITE("SceneQueries") {

    TEST_CASE("ScreenPointToRay through the viewport center follows the view direction") {
        const auto camera = FrontCamera();
        const auto ray = Nova::Core::Scene::ScreenPointToRay(camera, 0.5f, 0.5f);
        CHECK(ApproxEqual(ray.m_Direction, { 0.0f, 0.0f, -1.0f }, 1e-3f));

        // Top of the viewport (v = 0) points up (+Y), matching the Y-flipped projection.
        CHECK(Nova::Core::Scene::ScreenPointToRay(camera, 0.5f, 0.0f).m_Direction.y > 0.0f);
    }

    TEST_CASE("Raycast returns the closest mesh hit") {
        Scene scene("Test");
        const entt::entity front = AddPrimitive(scene, "Front", "Engine://Primitives/Cube", { 0.0f, 0.0f, 2.0f });
        AddPrimitive(scene, "Back", "Engine://Primitives/Cube", { 0.0f, 0.0f, -2.0f });

        Nova::Core::Scene::RaycastHit hit;
        REQUIRE(Nova::Core::Scene::Raycast(scene, Nova::Core::Math::Ray({ 0.0f, 0.0f, 10.0f }, { 0.0f, 0.0f, -1.0f }), hit));
        CHECK((hit.m_Entity == front));
        CHECK(hit.m_Distance == doctest::Approx(7.5f).epsilon(1e-3));

        CHECK_FALSE(Nova::Core::Scene::Raycast(scene, Nova::Core::Math::Ray({ 5.0f, 0.0f, 10.0f }, { 0.0f, 0.0f, -1.0f }), hit));
        CHECK_FALSE(Nova::Core::Scene::Raycast(scene, Nova::Core::Math::Ray({ 0.0f, 0.0f, 10.0f }, { 0.0f, 0.0f, -1.0f }), hit, 5.0f));
    }

    TEST_CASE("PickEntity and ComputeEntityWorldAABB") {
        Scene scene("Test");
        const entt::entity cube = AddPrimitive(scene, "Cube", "Engine://Primitives/Cube", { 0.0f, 0.0f, 0.0f });

        CHECK((Nova::Core::Scene::PickEntity(scene, FrontCamera(), 0.5f, 0.5f) == cube));
        CHECK((Nova::Core::Scene::PickEntity(scene, FrontCamera(), 0.0f, 0.0f) == entt::null));

        Nova::Core::Math::AABB bounds;
        REQUIRE(Nova::Core::Scene::ComputeEntityWorldAABB(scene, cube, bounds));
        CHECK(ApproxEqual(bounds.GetCenter(), { 0.0f, 0.0f, 0.0f }));
        CHECK_FALSE(Nova::Core::Scene::ComputeEntityWorldAABB(scene, scene.GetRootEntity(), bounds));
    }
}

TEST_SUITE("SceneRenderBatches") {

    TEST_CASE("Entities sharing a mesh are batched and materials are deduplicated") {
        Scene scene("Test");
        AddPrimitive(scene, "Cube1", "Engine://Primitives/Cube", { 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f });
        AddPrimitive(scene, "Cube2", "Engine://Primitives/Cube", { 2.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f });
        AddPrimitive(scene, "Sphere", "Engine://Primitives/Sphere", { 4.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f });

        const auto batches = Nova::Core::Renderer::BuildRenderBatches(scene, 10);
        CHECK(batches.m_Instances.size() == 3);
        CHECK(batches.m_Materials.size() == 2);
        REQUIRE(batches.m_Batches.size() == 2);

        uint32_t total = 0;
        for (const auto& batch : batches.m_Batches) {
            CHECK(batch.m_Mesh != nullptr);
            CHECK(batch.m_FirstInstance >= 10);
            total += batch.m_InstanceCount;
        }
        CHECK(total == 3);
    }
}