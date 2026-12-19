#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "Asset/AssetManager.h"
#include "Asset/AssetPack.h"
#include "Asset/AssetPackBuilder.h"
#include "Asset/Assets/MeshAsset.h"
#include "Asset/Assets/ShaderAsset.h"
#include "Core/FileSystem.h"
#include "Project/Project.h"
#include "Scene/Components/IDComponent.h"
#include "Scene/Components/MeshComponent.h"
#include "Scene/Components/MeshRendererComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Scene.h"
#include "Scene/SceneSerializer.h"
#include "TestHelpers.h"

using namespace Nova::Core::Scene::Components;
using Nova::Core::Buffer;
using Nova::Core::FileSystem;
using Nova::Core::Asset::AssetManager;
using Nova::Core::Asset::AssetPack;
using Nova::Core::Asset::AssetPackBuilder;
using Nova::Core::Asset::AssetPackEntryType;
using Nova::Core::Asset::AssetPackWriter;
using Nova::Core::Asset::Assets::MeshAsset;
using Nova::Core::Asset::Assets::MeshAssetDesc;
using Nova::Core::Asset::Assets::ShaderAsset;
using Nova::Core::Project::Project;
using Nova::Core::Scene::Scene;
using Nova::Core::Scene::SceneSerializer;

namespace {

    std::filesystem::path MakeTempDirectory(const char* name) {
        const auto dir = std::filesystem::temp_directory_path() / name;
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        return dir;
    }

    std::string ReadWholeFile(const std::filesystem::path& path) {
        std::ifstream is(path, std::ios::binary);
        return { std::istreambuf_iterator<char>(is), std::istreambuf_iterator<char>() };
    }

    void WriteWholeFile(const std::filesystem::path& path, const std::string& text) {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << text;
    }

    constexpr const char* kQuadObj =
        "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
        "f 1 2 3\nf 1 3 4\n";

    /** Restores the global state (active pack / project) whatever the test outcome. */
    struct PackStateGuard {
        ~PackStateGuard() {
            AssetPack::SetActive(nullptr);
            Project::Close();
        }
    };

} // namespace

TEST_SUITE("AssetPack") {

    TEST_CASE("Entries round-trip and are not readable in the file") {
        const auto dir = MakeTempDirectory("NovaPackTest");
        const auto file = dir / "Test.npack";

        const std::string secret = "Top secret level layout: the treasure is behind the waterfall.";
        AssetPackWriter writer;
        writer.Add("Project://Data/Secret.txt", AssetPackEntryType::Raw, secret);
        writer.Add("Project:/Data/Empty.bin", AssetPackEntryType::Raw, Buffer{});
        REQUIRE(writer.Contains("Project:///Data/Secret.txt"));

        std::string error;
        REQUIRE(writer.Write(file, error));

        // Neither contents nor entry names appear in clear.
        const std::string bytes = ReadWholeFile(file);
        CHECK(bytes.find("treasure") == std::string::npos);
        CHECK(bytes.find("Secret.txt") == std::string::npos);

        auto pack = AssetPack::Open(file, error);
        REQUIRE_MESSAGE(pack, error);
        CHECK(pack->GetEntries().size() == 2);
        CHECK(pack->Contains("Project://Data/Secret.txt"));
        CHECK_FALSE(pack->Contains("Project://Data/Missing.txt"));

        std::string text;
        REQUIRE(pack->ReadText("Project://Data/Secret.txt", text, error));
        CHECK(text == secret);

        Buffer empty;
        REQUIRE(pack->Read("Project://Data/Empty.bin", empty, error));
        CHECK(empty.Size == 0);

        std::filesystem::remove_all(dir);
    }

    TEST_CASE("Corrupted payloads are detected") {
        const auto dir = MakeTempDirectory("NovaPackCorruptTest");
        const auto file = dir / "Test.npack";

        AssetPackWriter writer;
        writer.Add("Project://a.txt", AssetPackEntryType::Raw, std::string("some payload"));
        std::string error;
        REQUIRE(writer.Write(file, error));

        auto pack = AssetPack::Open(file, error);
        REQUIRE(pack);
        const auto* entry = pack->Find("Project://a.txt");
        REQUIRE(entry);
        const uint64_t offset = entry->m_Offset;
        pack.reset();

        {
            std::fstream fs(file, std::ios::in | std::ios::out | std::ios::binary);
            fs.seekg(static_cast<std::streamoff>(offset));
            char c = 0;
            fs.read(&c, 1);
            fs.seekp(static_cast<std::streamoff>(offset));
            c = static_cast<char>(c ^ 0x5A);
            fs.write(&c, 1);
        }

        pack = AssetPack::Open(file, error);
        REQUIRE(pack);
        Buffer data;
        CHECK_FALSE(pack->Read("Project://a.txt", data, error));

        CHECK_FALSE(AssetPack::Open(dir / "Missing.npack", error));
        std::filesystem::remove_all(dir);
    }

    TEST_CASE("Cooked meshes round-trip") {
        auto cube = AssetManager::Get().AcquireAndLoad<MeshAsset>("Engine://Primitives/Cube");
        REQUIRE(cube->IsLoaded());

        Buffer cooked;
        REQUIRE(MeshAsset::Cook(*cube->GetCPUMesh(), cooked));

        std::string error;
        auto mesh = MeshAsset::LoadCooked(cooked, error);
        REQUIRE_MESSAGE(mesh, error);
        CHECK(mesh->GetVertexCount() == cube->GetCPUMesh()->GetVertexCount());
        CHECK(mesh->GetIndexCount() == cube->GetCPUMesh()->GetIndexCount());
        CHECK(std::memcmp(mesh->GetVertexBuffer().Data, cube->GetCPUMesh()->GetVertexBuffer().Data,
            static_cast<size_t>(mesh->GetVertexBuffer().Size)) == 0);

        cooked.Data[0] ^= 0xFF;
        CHECK_FALSE(MeshAsset::LoadCooked(cooked, error));
    }

    TEST_CASE("A project builds into a pack the game loads without the project files") {
        PackStateGuard guard;
        const auto dir = MakeTempDirectory("NovaPackProjectTest");

        auto project = Project::New(dir, "PackedGame");
        REQUIRE(project);
        WriteWholeFile(dir / "Assets" / "Meshes" / "Quad.obj", kQuadObj);
        WriteWholeFile(dir / "Assets" / "Data" / "Dialogs.txt", "Hello traveler");

        {
            Scene scene("Main");
            auto quad = AssetManager::Get().Acquire<MeshAsset>("Project://Meshes/Quad.obj", MeshAssetDesc{ .m_AABBTreeDepth = 1 });
            REQUIRE(AssetManager::Get().Load(quad));
            const entt::entity entity = scene.CreateEntity("Quad");
            scene.GetRegistry().emplace<TransformComponent>(entity);
            scene.GetRegistry().emplace<MeshRendererComponent>(entity);
            scene.GetRegistry().emplace<MeshComponent>(entity, quad);
            REQUIRE(SceneSerializer(scene).Serialize("Project://Scenes/Main.nscene"));
        }

        // Without a start scene the build is refused.
        auto report = AssetPackBuilder::BuildProject(*project, dir / "Build" / "PackedGame.npack");
        CHECK_FALSE(report.m_Success);

        project->GetConfig().m_StartScene = "Project://Scenes/Main.nscene";
        report = AssetPackBuilder::BuildProject(*project, dir / "Build" / "PackedGame.npack");
        REQUIRE_MESSAGE(report.m_Success, report.m_Error);
        CHECK(report.m_SceneCount == 1);
        CHECK(report.m_MeshCount == 1);
        CHECK(report.m_RawCount == 1);
        CHECK(report.m_ShaderCount >= 8);

        // Game side: only the pack is available.
        Project::Close();
        std::filesystem::remove_all(dir / "Assets");

        std::string error;
        auto pack = AssetPack::Open(dir / "Build" / "PackedGame.npack", error);
        REQUIRE_MESSAGE(pack, error);
        AssetPack::SetActive(pack);

        auto packed = Project::LoadFromPack();
        REQUIRE(packed);
        CHECK(packed->IsPacked());
        CHECK(packed->GetConfig().m_Name == "PackedGame");

        Scene scene("Loading");
        REQUIRE(SceneSerializer(scene).Deserialize(packed->GetConfig().m_StartScene));
        CHECK(scene.GetName() == "Main");
        CHECK(scene.GetRegistry().view<IDComponent>().size() == 1);

        // Fresh asset instances (not the AssetManager cache) prove the data comes from the pack.
        MeshAsset quad("Project://Meshes/Quad.obj");
        REQUIRE(quad.Load());
        CHECK(quad.GetCPUMesh()->GetIndexCount() == 6);

        ShaderAsset shader("Engine://Shaders/Scene.vert.slang");
        REQUIRE_MESSAGE(shader.Compile(), shader.GetLastLog());
        CHECK(shader.GetBinary().Size > 0);
        CHECK(shader.GetSource().empty()); // cooked: loaded without compiling the source
        CHECK_FALSE(shader.GetReflection().m_Sets.empty());

        std::string dialogs;
        REQUIRE(Nova::Core::Asset::ReadAssetTextFile("Project://Data/Dialogs.txt", dialogs, error));
        CHECK(dialogs == "Hello traveler");

        AssetPack::SetActive(nullptr);
        pack.reset();
        std::filesystem::remove_all(dir);
    }
}