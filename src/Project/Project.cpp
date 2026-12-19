#include "Project/Project.h"

#include <mutex>

#include "Asset/AssetPack.h"
#include "Core/FileSystem.h"
#include "Core/Log.h"
#include "Project/ProjectSerializer.h"

namespace Nova::Core::Project {

    namespace {
        std::mutex g_ActiveMutex;
        std::shared_ptr<Project> g_ActiveProject;
    }

    std::filesystem::path Project::GetAssetDirectory() const {
        if (IsPacked())
            return {};
        return (m_ProjectDirectory / m_Config.m_AssetDirectory).lexically_normal();
    }

    std::filesystem::path Project::ToVirtualPath(const std::filesystem::path& fileSystemPath) const {
        if (FileSystem::IsVirtualPath(fileSystemPath))
            return FileSystem::Normalize(fileSystemPath);
        if (IsPacked())
            return fileSystemPath;

        const std::filesystem::path absolute = FileSystem::Absolute(fileSystemPath).lexically_normal();
        const std::filesystem::path relative = absolute.lexically_relative(GetAssetDirectory());
        if (relative.empty() || *relative.begin() == "..")
            return fileSystemPath;
        return std::filesystem::path(std::string(kMountName) + "://" + relative.generic_string());
    }

    void Project::SetProjectFile(const std::filesystem::path& projectFile) {
        m_ProjectFile = FileSystem::Absolute(projectFile).lexically_normal();
        m_ProjectDirectory = m_ProjectFile.parent_path();
    }

    std::shared_ptr<Project> Project::GetActive() {
        std::lock_guard lock(g_ActiveMutex);
        return g_ActiveProject;
    }

    void Project::Activate(std::shared_ptr<Project> project) {
        if (project && !project->IsPacked())
            FileSystem::Mount(kMountName, project->GetAssetDirectory());
        else
            FileSystem::Unmount(kMountName);

        std::lock_guard lock(g_ActiveMutex);
        g_ActiveProject = std::move(project);
    }

    std::shared_ptr<Project> Project::New(const std::filesystem::path& directory, const std::string& name) {
        auto project = std::make_shared<Project>();
        project->m_Config.m_Name = name.empty() ? "Untitled" : name;
        project->SetProjectFile(directory / (project->m_Config.m_Name + kFileExtension));

        if (FileSystem::Exists(project->m_ProjectFile)) {
            NOVA_LOG_ERROR(("Project::New: a project already exists at " + project->m_ProjectFile.string()).c_str());
            return nullptr;
        }

        const std::filesystem::path assets = project->GetAssetDirectory();
        for (const char* folder : { "Scenes", "Meshes", "Textures", "Shaders" }) {
            if (!FileSystem::CreateDirectories(assets / folder)) {
                NOVA_LOG_ERROR(("Project::New: cannot create " + (assets / folder).string()).c_str());
                return nullptr;
            }
        }

        if (!ProjectSerializer(*project).Serialize(project->m_ProjectFile))
            return nullptr;

        Activate(project);
        NOVA_LOG_INFO(("Created project '" + project->m_Config.m_Name + "' at " + project->m_ProjectDirectory.string()).c_str());
        return project;
    }

    std::shared_ptr<Project> Project::Load(const std::filesystem::path& projectFile) {
        auto project = std::make_shared<Project>();
        if (!ProjectSerializer(*project).Deserialize(projectFile))
            return nullptr;

        project->SetProjectFile(projectFile);
        Activate(project);
        NOVA_LOG_INFO(("Loaded project '" + project->m_Config.m_Name + "' from " + project->m_ProjectFile.string()).c_str());
        return project;
    }

    std::shared_ptr<Project> Project::LoadFromPack() {
        auto pack = Asset::AssetPack::GetActive();
        if (!pack) {
            NOVA_LOG_ERROR("Project::LoadFromPack: no active asset pack.");
            return nullptr;
        }

        std::string yaml;
        std::string error;
        if (!pack->ReadText(Asset::AssetPack::kProjectEntryPath, yaml, error)) {
            NOVA_LOG_ERROR(("Project::LoadFromPack: " + error).c_str());
            return nullptr;
        }

        auto project = std::make_shared<Project>();
        if (!ProjectSerializer(*project).DeserializeFromString(yaml))
            return nullptr;

        Activate(project);
        NOVA_LOG_INFO(("Loaded project '" + project->m_Config.m_Name + "' from " + pack->GetFilePath().string()).c_str());
        return project;
    }

    bool Project::SaveActive(const std::filesystem::path& projectFile) {
        auto project = GetActive();
        if (!project) {
            NOVA_LOG_ERROR("Project::SaveActive: no active project.");
            return false;
        }

        if (!projectFile.empty()) {
            project->SetProjectFile(projectFile);
            Activate(project);
        }
        if (project->IsPacked()) {
            NOVA_LOG_ERROR("Project::SaveActive: a project loaded from an asset pack cannot be saved.");
            return false;
        }
        return ProjectSerializer(*project).Serialize(project->m_ProjectFile);
    }

    void Project::Close() {
        Activate(nullptr);
    }

} // namespace Nova::Core::Project