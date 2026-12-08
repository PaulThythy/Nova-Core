#include <glm/gtc/matrix_transform.hpp>

#include "Scene/Components/IDComponent.h"
#include "Scene/Components/NameComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Scene.h"
#include "TestHelpers.h"

using Nova::Core::Scene::Scene;
using Nova::Core::Scene::Components::NameComponent;
using Nova::Core::Scene::Components::TransformComponent;
using Nova::Tests::ApproxEqual;

TEST_SUITE("Scene") {

    TEST_CASE("New entities are named, identified and attached to the root") {
        Scene scene("Test");
        const entt::entity root = scene.GetRootEntity();
        REQUIRE((root != entt::null));

        const entt::entity a = scene.CreateEntity("A");
        const entt::entity unnamed = scene.CreateEntity("");

        CHECK((scene.GetParent(a) == root));
        CHECK(scene.GetChildren(root).size() == 2);
        CHECK(scene.GetRegistry().get<NameComponent>(a).m_Name == "A");
        CHECK(scene.GetRegistry().get<NameComponent>(unnamed).m_Name == "Entity");

        const auto id = scene.GetRegistry().get<Nova::Core::Scene::Components::IDComponent>(a).m_ID;
        CHECK((scene.GetEntityByUUID(id) == a));
    }

    TEST_CASE("Parenting rejects cycles and the root") {
        Scene scene("Test");
        const entt::entity parent = scene.CreateEntity("Parent");
        const entt::entity child = scene.CreateEntity("Child");

        REQUIRE(scene.ParentEntity(child, parent));
        CHECK((scene.GetParent(child) == parent));
        CHECK(scene.GetChildren(parent).size() == 1);

        CHECK_FALSE(scene.ParentEntity(parent, child));
        CHECK_FALSE(scene.ParentEntity(parent, parent));
        CHECK_FALSE(scene.ParentEntity(scene.GetRootEntity(), child));

        scene.UnparentEntity(child);
        CHECK((scene.GetParent(child) == scene.GetRootEntity()));
        CHECK(scene.GetChildren(parent).empty());
    }

    TEST_CASE("World transforms compose along the hierarchy") {
        Scene scene("Test");
        auto& registry = scene.GetRegistry();

        const entt::entity parent = scene.CreateEntity("Parent");
        registry.emplace<TransformComponent>(parent, glm::vec3(10.0f, 0.0f, 0.0f), glm::vec3(0.0f), glm::vec3(2.0f));
        const entt::entity child = scene.CreateEntity("Child");
        registry.emplace<TransformComponent>(child, glm::vec3(1.0f, 0.0f, 0.0f));

        // Reparenting keeps the world pose: the child ends up at local x = (1 - 10) / 2.
        REQUIRE(scene.ParentEntity(child, parent));
        CHECK(ApproxEqual(glm::vec3(scene.GetWorldTransform(child)[3]), { 1.0f, 0.0f, 0.0f }));
        CHECK(registry.get<TransformComponent>(child).m_Translation.x == doctest::Approx(-4.5f));

        registry.get<TransformComponent>(child).m_Translation = { 1.0f, 0.0f, 0.0f };
        CHECK(ApproxEqual(glm::vec3(scene.GetWorldTransform(child)[3]), { 12.0f, 0.0f, 0.0f }));
    }

    TEST_CASE("SetWorldTransform writes the matching local transform") {
        Scene scene("Test");
        auto& registry = scene.GetRegistry();

        const entt::entity parent = scene.CreateEntity("Parent");
        registry.emplace<TransformComponent>(parent, glm::vec3(0.0f, 5.0f, 0.0f), glm::vec3(0.0f, glm::radians(90.0f), 0.0f), glm::vec3(1.0f));
        const entt::entity child = scene.CreateEntity("Child");
        registry.emplace<TransformComponent>(child);
        REQUIRE(scene.ParentEntity(child, parent));

        const glm::mat4 target = glm::translate(glm::mat4(1.0f), { 3.0f, 1.0f, -2.0f })
            * glm::rotate(glm::mat4(1.0f), glm::radians(20.0f), { 1.0f, 0.0f, 0.0f });
        scene.SetWorldTransform(child, target);
        CHECK(ApproxEqual(scene.GetWorldTransform(child), target));
    }

    TEST_CASE("DestroyEntity removes the whole subtree") {
        Scene scene("Test");
        const entt::entity parent = scene.CreateEntity("Parent");
        const entt::entity child = scene.CreateEntity("Child");
        REQUIRE(scene.ParentEntity(child, parent));

        scene.DestroyEntity(parent);
        CHECK_FALSE(scene.GetRegistry().valid(parent));
        CHECK_FALSE(scene.GetRegistry().valid(child));
        CHECK(scene.GetChildren(scene.GetRootEntity()).empty());

        scene.DestroyEntity(scene.GetRootEntity());
        CHECK(scene.GetRegistry().valid(scene.GetRootEntity()));
    }

    TEST_CASE("Clear keeps a valid root") {
        Scene scene("Test");
        scene.CreateEntity("A");
        scene.Clear();

        const entt::entity root = scene.GetRootEntity();
        REQUIRE(scene.GetRegistry().valid(root));
        CHECK(scene.GetChildren(root).empty());

        const entt::entity b = scene.CreateEntity("B");
        CHECK((scene.GetParent(b) == root));
        CHECK((scene.GetMainCamera() == entt::null));
    }
}