#include <filesystem>

#include "Core/FileSystem.h"
#include "TestHelpers.h"

using Nova::Core::FileSystem;

TEST_SUITE("FileSystem mounts") {

    TEST_CASE("Engine is mounted by default") {
        CHECK(FileSystem::IsMounted("Engine"));
        CHECK(std::filesystem::exists(FileSystem::Resolve("Engine://Shaders")));
    }

    TEST_CASE("Virtual path detection") {
        CHECK(FileSystem::IsVirtualPath("Engine://Shaders/Scene.vert.slang"));
        CHECK(FileSystem::IsVirtualPath("My_Mount-2:/a/b"));
        CHECK_FALSE(FileSystem::IsVirtualPath("C:/Windows/System32"));
        CHECK_FALSE(FileSystem::IsVirtualPath("relative/path.txt"));
        CHECK_FALSE(FileSystem::IsVirtualPath("/absolute/path.txt"));
        CHECK_FALSE(FileSystem::IsVirtualPath("bad name://x"));
    }

    // libstdc++ generic_string() collapses "//", so compare the stored form.
    TEST_CASE("Normalize produces the canonical Name://relative form") {
        CHECK(FileSystem::Normalize("Assets:/Meshes/a.obj").string() == "Assets://Meshes/a.obj");
        CHECK(FileSystem::Normalize("Assets:///Meshes/a.obj").string() == "Assets://Meshes/a.obj");
        CHECK(FileSystem::Normalize("not/virtual").string() == "not/virtual");
    }

    TEST_CASE("Mount, Resolve and Unmount") {
        const std::filesystem::path root = std::filesystem::temp_directory_path() / "NovaVfsTest";
        FileSystem::Mount("NovaVfsTest", root);
        REQUIRE(FileSystem::IsMounted("NovaVfsTest"));

        const std::filesystem::path resolved = FileSystem::Resolve("NovaVfsTest://Textures/../Meshes/a.obj");
        CHECK(resolved == (std::filesystem::absolute(root) / "Meshes" / "a.obj").lexically_normal());

        bool listed = false;
        for (const auto& [name, mountRoot] : FileSystem::GetMounts())
            listed |= name == "NovaVfsTest";
        CHECK(listed);

        FileSystem::Unmount("NovaVfsTest");
        CHECK_FALSE(FileSystem::IsMounted("NovaVfsTest"));
        // Unknown mounts resolve to the input unchanged.
        CHECK(FileSystem::Resolve("NovaVfsTest://a.obj").string() == "NovaVfsTest://a.obj");
    }
}