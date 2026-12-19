#include <filesystem>
#include <memory>

#include "Asset/AssetManager.h"
#include "Asset/Assets/MeshAsset.h"
#include "Core/FileSystem.h"
#include "Math/Camera.h"
#include "Math/Light.h"
#include "Project/Project.h"
#include "Scene/Components/CameraComponent.h"
#include "Scene/Components/IDComponent.h"
#include "Scene/Components/LightComponent.h"
#include "Scene/Components/MeshComponent.h"
#include "Scene/Components/MeshRendererComponent.h"
#include "Scene/Components/NameComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Scene.h"
#include "Scene/SceneSerializer.h"
#include "TestHelpers.h"

using namespace Nova::Core::Scene::Components;
using Nova::Core::FileSystem;
using Nova::Core::UUID;
using Nova::Core::Asset::AssetManager;
using Nova::Core::Asset::Assets::MeshAsset;
using Nova::Core::Asset::Assets::MeshAssetDesc;
using Nova::Core::Project::Project;
using Nova::Core::Scene::Scene;
using Nova::Core::Scene::SceneSerializer;
using Nova::Tests::ApproxEqual;

namespace {

    entt::entity AddMesh(Scene& scene, const char* name, const char* uri, const glm::vec3& translation) {
        auto mesh = AssetManager::Get().Acquire<MeshAsset>(uri, MeshAssetDesc{ .m_AABBTreeDepth = 1 });
        REQUIRE(AssetManager::Get().Load(mesh));

        auto& registry = scene.GetRegistry();
        const entt::entity entity = scene.CreateEntity(name);
        registry.emplace<TransformComponent>(entity, translation, glm::vec3(0.1f, 0.2f, 0.3f), glm::vec3(2.0f));
        registry.emplace<MeshRendererComponent>(entity);
        registry.emplace<MeshComponent>(entity, mesh);
        return entity;
    }

    UUID IdOf(const Scene& scene, entt::entity entity) {
        return scene.GetRegistry().get<IDComponent>(entity).m_ID;
    }

    std::filesystem::path MakeTempDirectory(const char* name) {
        const auto dir = std::filesystem::temp_directory_path() / name;
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        return dir;
    }

} // namespace

TEST_SUITE("SceneSerializer") {

    TEST_CASE("Scene round-trips through YAML") {
        Scene source("RoundTrip");
        auto& registry = source.GetRegistry();

        const entt::entity camera = source.CreateEntity("Camera");
        registry.emplace<CameraComponent>(camera, std::make_shared<Nova::Core::Math::Camera>(
            glm::vec3(1.0f, 2.0f, 3.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f), 60.0f, 2.0f, 0.5f, 500.0f), true);
        source.SetMainCamera(camera);

        const entt::entity parent = AddMesh(source, "Parent", "Engine://Primitives/Cube", { 1.0f, 0.0f, 0.0f });
        const entt::entity child = AddMesh(source, "Child", "Engine://Primitives/Torus", { 0.0f, 3.0f, 0.0f });
        REQUIRE(source.ParentEntity(child, parent));
        const glm::vec3 childLocal = registry.get<TransformComponent>(child).m_Translation;

        auto& material = registry.get<MeshRendererComponent>(child).m_Material;
        material.m_BaseColor = { 0.25f, 0.5f, 0.75f };
        material.m_Metalness = 0.6f;
        material.m_IsOpaque = 0;

        const entt::entity spot = source.CreateEntity("Spot");
        registry.emplace<TransformComponent>(spot, glm::vec3(0.0f, 5.0f, 0.0f));
        auto light = std::make_shared<Nova::Core::Math::Light>();
        light->m_Type = Nova::Core::Math::LightType::Spot;
        light->m_Intensity = 8.0f;
        light->m_OuterCone = 40.0f;
        light->m_LightShadow = true;
        registry.emplace<LightComponent>(spot, light);

        const std::string yaml = SceneSerializer(source).SerializeToString();

        Scene loaded("Other");
        REQUIRE(SceneSerializer(loaded).DeserializeFromString(yaml));
        auto& loadedRegistry = loaded.GetRegistry();

        CHECK(loaded.GetName() == "RoundTrip");
        CHECK(loadedRegistry.view<IDComponent>().size() == 4);

        const entt::entity loadedCamera = loaded.GetEntityByUUID(IdOf(source, camera));
        const entt::entity loadedParent = loaded.GetEntityByUUID(IdOf(source, parent));
        const entt::entity loadedChild = loaded.GetEntityByUUID(IdOf(source, child));
        const entt::entity loadedSpot = loaded.GetEntityByUUID(IdOf(source, spot));
        REQUIRE((loadedCamera != entt::null));
        REQUIRE((loadedParent != entt::null));
        REQUIRE((loadedChild != entt::null));
        REQUIRE((loadedSpot != entt::null));

        CHECK((loaded.GetMainCamera() == loadedCamera));
        CHECK((loaded.GetParent(loadedChild) == loadedParent));
        CHECK(ApproxEqual(loadedRegistry.get<TransformComponent>(loadedChild).m_Translation, childLocal));
        CHECK(ApproxEqual(loaded.GetWorldTransform(loadedChild), source.GetWorldTransform(child)));
        CHECK(loadedRegistry.get<NameComponent>(loadedChild).m_Name == "Child");

        const auto& cc = loadedRegistry.get<CameraComponent>(loadedCamera);
        CHECK(cc.m_IsPrimary);
        CHECK(cc.m_Camera->m_FOV == doctest::Approx(60.0f));
        CHECK(ApproxEqual(cc.m_Camera->m_LookFrom, { 1.0f, 2.0f, 3.0f }));

        const auto& loadedMaterial = loadedRegistry.get<MeshRendererComponent>(loadedChild).m_Material;
        CHECK(ApproxEqual(loadedMaterial.m_BaseColor, { 0.25f, 0.5f, 0.75f }));
        CHECK(loadedMaterial.m_Metalness == doctest::Approx(0.6f));
        CHECK(loadedMaterial.m_IsOpaque == 0);

        const auto& loadedLight = *loadedRegistry.get<LightComponent>(loadedSpot).m_Light;
        CHECK(loadedLight.m_Type == Nova::Core::Math::LightType::Spot);
        CHECK(loadedLight.m_Intensity == doctest::Approx(8.0f));
        CHECK(loadedLight.m_OuterCone == doctest::Approx(40.0f));
        CHECK(loadedLight.m_LightShadow);

        // Same virtual path -> same asset, and the AABB tree is rebuilt from the loaded mesh.
        const auto& mc = loadedRegistry.get<MeshComponent>(loadedChild);
        CHECK((mc.m_Mesh == registry.get<MeshComponent>(child).m_Mesh));
        CHECK(mc.m_AABBTreeDepth == 1);
        CHECK(mc.m_AABBTree.IsBuilt());

        // Stable output: saving the loaded scene again gives the same document.
        CHECK(SceneSerializer(loaded).SerializeToString() == yaml);
    }

    TEST_CASE("Asset references skip procedural primitives") {
        const std::string yaml = R"(
Scene: Refs
Entities:
  - Entity: 1000
    MeshComponent: { Mesh: "Engine://Primitives/Cube" }
  - Entity: 1001
    MeshComponent: { Mesh: "Project://Meshes/a.obj" }
  - Entity: 1002
    MeshComponent: { Mesh: "Project://Meshes/a.obj" }
)";
        const auto references = SceneSerializer::CollectAssetReferences(yaml);
        REQUIRE(references.size() == 1);
        CHECK(FileSystem::Normalize(references[0]).string() == "Project://Meshes/a.obj");
    }

    TEST_CASE("Invalid documents are rejected without touching the scene") {
        Scene scene("Kept");
        scene.CreateEntity("A");
        CHECK_FALSE(SceneSerializer(scene).DeserializeFromString("not: [a scene"));
        CHECK_FALSE(SceneSerializer(scene).DeserializeFromString("Project: {}"));
        CHECK(scene.GetName() == "Kept");
        CHECK(scene.GetRegistry().view<IDComponent>().size() == 1);
    }
}

TEST_SUITE("Project") {

    TEST_CASE("New, save and load a project") {
        const auto dir = MakeTempDirectory("NovaProjectTest");

        auto project = Project::New(dir, "MyGame");
        REQUIRE(project);
        CHECK(Project::GetActive() == project);
        CHECK(std::filesystem::exists(dir / "MyGame.nproj"));
        CHECK(std::filesystem::is_directory(dir / "Assets" / "Scenes"));

        // The asset directory is mounted as Project://.
        CHECK(FileSystem::Resolve("Project://Scenes/Main.nscene") ==
              (std::filesystem::absolute(dir) / "Assets" / "Scenes" / "Main.nscene").lexically_normal());
        CHECK(project->ToVirtualPath(dir / "Assets" / "Meshes" / "a.obj").string() == "Project://Meshes/a.obj");
        CHECK(project->ToVirtualPath(dir / "Outside.obj") == dir / "Outside.obj");

        project->GetConfig().m_StartScene = "Project://Scenes/Main.nscene";
        REQUIRE(Project::SaveActive());
        CHECK_FALSE(Project::New(dir, "MyGame"));

        Project::Close();
        CHECK_FALSE(Project::GetActive());
        CHECK_FALSE(FileSystem::IsMounted(Project::kMountName));

        auto loaded = Project::Load(dir / "MyGame.nproj");
        REQUIRE(loaded);
        CHECK(loaded->GetConfig().m_Name == "MyGame");
        CHECK(FileSystem::Normalize(loaded->GetConfig().m_StartScene).string() == "Project://Scenes/Main.nscene");
        CHECK(loaded->GetProjectDirectory() == std::filesystem::absolute(dir).lexically_normal());
        CHECK(FileSystem::IsMounted(Project::kMountName));

        Project::Close();
        std::filesystem::remove_all(dir);
    }
}