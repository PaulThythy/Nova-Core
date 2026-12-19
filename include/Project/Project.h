#ifndef PROJECT_H
#define PROJECT_H

#include <filesystem>
#include <memory>
#include <string>

#include "Api.h"

namespace Nova::Core::Project {

    struct NOVA_API ProjectDesc {
        std::string m_Name = "Untitled";
        /** Scene the game starts with, as a virtual path (`Project://Scenes/Main.nscene`). */
        std::filesystem::path m_StartScene;
        /** Asset root, relative to the project directory. Mounted as `Project://`. */
        std::filesystem::path m_AssetDirectory = "Assets";
    };

    /**
     * A game project: a `.nproj` file next to an asset directory holding the project's scenes,
     * meshes, textures, shaders...
     *
     * One project is active at a time. Activating a project mounts its asset directory as
     * `Project://`, so scenes reference assets with paths that stay valid when the project moves
     * and once its assets are packed (AssetPack) into a shipped game.
     */
    class NOVA_API Project {
    public:
        static constexpr const char* kMountName = "Project";
        static constexpr const char* kFileExtension = ".nproj";

        ProjectDesc& GetConfig() { return m_Config; }
        const ProjectDesc& GetConfig() const { return m_Config; }

        /** Directory holding the `.nproj` file (empty for a project loaded from an asset pack). */
        const std::filesystem::path& GetProjectDirectory() const { return m_ProjectDirectory; }
        const std::filesystem::path& GetProjectFile() const { return m_ProjectFile; }
        /** Filesystem location of the asset directory (empty for a project loaded from an asset pack). */
        std::filesystem::path GetAssetDirectory() const;

        /** True when loaded from an asset pack (shipped game): there is no project directory. */
        bool IsPacked() const { return m_ProjectFile.empty(); }

        /** `Project://relative` for a file inside the asset directory, `path` unchanged otherwise. */
        std::filesystem::path ToVirtualPath(const std::filesystem::path& fileSystemPath) const;

        static std::shared_ptr<Project> GetActive();

        /**
         * Creates `<directory>/<name>.nproj` and the asset directory, then activates the project.
         * Fails when the directory already holds that project file.
         */
        static std::shared_ptr<Project> New(const std::filesystem::path& directory, const std::string& name);
        static std::shared_ptr<Project> Load(const std::filesystem::path& projectFile);
        /** Activates the project stored in the active AssetPack. */
        static std::shared_ptr<Project> LoadFromPack();
        /** Saves the active project to its file, or to `projectFile` which then becomes its file. */
        static bool SaveActive(const std::filesystem::path& projectFile = {});
        /** Deactivates the active project and unmounts `Project://`. */
        static void Close();

    private:
        static void Activate(std::shared_ptr<Project> project);
        void SetProjectFile(const std::filesystem::path& projectFile);

        ProjectDesc m_Config;
        std::filesystem::path m_ProjectFile;
        std::filesystem::path m_ProjectDirectory;
    };

} // namespace Nova::Core::Project

#endif // PROJECT_H