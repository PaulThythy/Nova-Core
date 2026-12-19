#include "Asset/AssetPackBuilder.h"

#include <algorithm>
#include <cctype>

#include "Asset/AssetPack.h"
#include "Asset/Assets/MeshAsset.h"
#include "Asset/Assets/ShaderAsset.h"
#include "Asset/Assets/TextureAsset.h"
#include "Core/FileSystem.h"
#include "Core/Log.h"
#include "Project/Project.h"
#include "Project/ProjectSerializer.h"
#include "Renderer/RHI/RHI_ShaderCompiler.h"
#include "Scene/SceneSerializer.h"

namespace Nova::Core::Asset {

    using Assets::MeshAsset;
    using Assets::ShaderAsset;
    using Assets::TextureAsset;

    namespace {

        std::string LowerExtension(const std::filesystem::path& path) {
            std::string ext = path.extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return ext;
        }

        bool IsStageShader(const std::filesystem::path& path) {
            return Renderer::RHI::ShaderStageFromFileExtension(path) != Renderer::RHI::RHI_ShaderStage::Unknown;
        }

        class Builder {
        public:
            explicit Builder(AssetPackBuildReport& report) : m_Report(report) {}

            AssetPackWriter& GetWriter() { return m_Writer; }

            void Warn(std::string message) {
                NOVA_LOG_WARN(("AssetPackBuilder: " + message).c_str());
                m_Report.m_Warnings.push_back(std::move(message));
            }

            bool AddMesh(const std::filesystem::path& virtualPath) {
                std::string error;
                auto mesh = MeshAsset::ImportFromFile(FileSystem::Resolve(virtualPath), error);
                Buffer cooked;
                if (!mesh || !MeshAsset::Cook(*mesh, cooked)) {
                    Warn("mesh '" + virtualPath.generic_string() + "' skipped: " + error);
                    return false;
                }
                m_Writer.Add(virtualPath, AssetPackEntryType::Mesh, std::move(cooked));
                ++m_Report.m_MeshCount;
                return true;
            }

            bool AddShader(const std::filesystem::path& virtualPath) {
                ShaderAsset shader(virtualPath);
                Buffer cooked;
                if (!shader.Compile() || !shader.Cook(cooked)) {
                    m_Report.m_Error = "shader '" + virtualPath.generic_string() + "' failed to compile:\n" + shader.GetLastLog();
                    return false;
                }
                m_Writer.Add(virtualPath, AssetPackEntryType::Shader, std::move(cooked));
                ++m_Report.m_ShaderCount;
                return true;
            }

            bool AddFile(const std::filesystem::path& virtualPath, AssetPackEntryType type) {
                Buffer data;
                std::string error;
                if (!FileSystem::ReadBinaryFile(FileSystem::Resolve(virtualPath), data, error)) {
                    Warn(error);
                    return false;
                }
                m_Writer.Add(virtualPath, type, std::move(data));
                return true;
            }

            /** Adds every file of `directory`, addressed as `<mount>://<relative path>`. */
            bool AddDirectory(const std::filesystem::path& directory, const std::string& mount) {
                std::error_code ec;
                for (auto it = std::filesystem::recursive_directory_iterator(directory, ec);
                     !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
                    const std::filesystem::path& file = it->path();
                    if (file.filename().string().starts_with('.')) {
                        if (it->is_directory())
                            it.disable_recursion_pending();
                        continue;
                    }
                    if (!it->is_regular_file())
                        continue;

                    const std::filesystem::path virtualPath =
                        mount + "://" + file.lexically_relative(directory).generic_string();
                    if (!AddProjectFile(virtualPath))
                        return false;
                }
                if (ec) {
                    m_Report.m_Error = "cannot list " + directory.string() + ": " + ec.message();
                    return false;
                }
                return true;
            }

            /** Returns false only on fatal errors (shader compilation). */
            bool AddProjectFile(const std::filesystem::path& virtualPath) {
                const std::string ext = LowerExtension(virtualPath);

                if (ext == Scene::SceneSerializer::kFileExtension) {
                    std::string yaml;
                    std::string error;
                    if (!FileSystem::ReadTextFile(FileSystem::Resolve(virtualPath), yaml, error)) {
                        Warn(error);
                        return true;
                    }
                    for (auto& reference : Scene::SceneSerializer::CollectAssetReferences(yaml))
                        m_SceneReferences.push_back(std::move(reference));
                    m_Writer.Add(virtualPath, AssetPackEntryType::Scene, yaml);
                    ++m_Report.m_SceneCount;
                    return true;
                }
                if (ShaderAsset::IsSupportedFileExtension(virtualPath))
                    return IsStageShader(virtualPath) ? AddShader(virtualPath) : true; // includes are compiled in
                if (ext == Project::Project::kFileExtension || ext == ".mtl")
                    return true;
                if (MeshAsset::IsSupportedFileExtension(virtualPath)) {
                    AddMesh(virtualPath);
                    return true;
                }
                if (TextureAsset::IsSupportedFileExtension(virtualPath)) {
                    if (AddFile(virtualPath, AssetPackEntryType::Texture))
                        ++m_Report.m_TextureCount;
                    return true;
                }
                if (AddFile(virtualPath, AssetPackEntryType::Raw))
                    ++m_Report.m_RawCount;
                return true;
            }

            /** Assets scenes use from outside the project (other mounts, absolute paths). */
            void AddExternalSceneReferences() {
                for (const auto& reference : m_SceneReferences) {
                    if (m_Writer.Contains(reference))
                        continue;
                    if (!FileSystem::Exists(FileSystem::Resolve(reference))) {
                        Warn("scene asset '" + reference.generic_string() + "' not found");
                        continue;
                    }
                    if (MeshAsset::IsSupportedFileExtension(reference))
                        AddMesh(reference);
                    else
                        Warn("scene asset '" + reference.generic_string() + "' has an unsupported type");
                }
            }

        private:
            AssetPackBuildReport& m_Report;
            AssetPackWriter m_Writer;
            std::vector<std::filesystem::path> m_SceneReferences;
        };

    } // namespace

    AssetPackBuildReport AssetPackBuilder::BuildProject(const Project::Project& project, const std::filesystem::path& outputFile) {
        AssetPackBuildReport report;
        Builder builder(report);

        if (project.IsPacked()) {
            report.m_Error = "the project was loaded from an asset pack";
            return report;
        }

        const auto& config = project.GetConfig();
        if (config.m_StartScene.empty()) {
            report.m_Error = "the project has no start scene";
            return report;
        }

        // The project is saved through a copy: the packed one is never used to locate files.
        Project::Project packed = project;
        builder.GetWriter().Add(AssetPack::kProjectEntryPath, AssetPackEntryType::Project,
            Project::ProjectSerializer(packed).SerializeToString());

        if (!builder.AddDirectory(project.GetAssetDirectory(), Project::Project::kMountName))
            return report;

        const std::filesystem::path engineShaders = FileSystem::Resolve("Engine://Shaders");
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(engineShaders, ec)) {
            if (!entry.is_regular_file() || !IsStageShader(entry.path()))
                continue;
            if (!builder.AddShader("Engine://Shaders/" + entry.path().filename().generic_string()))
                return report;
        }
        if (ec) {
            report.m_Error = "cannot list engine shaders in " + engineShaders.string() + ": " + ec.message();
            return report;
        }

        builder.AddExternalSceneReferences();

        if (!builder.GetWriter().Contains(config.m_StartScene)) {
            report.m_Error = "start scene '" + config.m_StartScene.generic_string() + "' is not in the project assets";
            return report;
        }

        if (!builder.GetWriter().Write(outputFile, report.m_Error))
            return report;

        std::error_code sizeError;
        report.m_PackSize = std::filesystem::file_size(outputFile, sizeError);
        report.m_Success = true;
        NOVA_LOG_INFO(("AssetPackBuilder: wrote " + outputFile.string() + " (" +
            std::to_string(builder.GetWriter().GetEntryCount()) + " entries)").c_str());
        return report;
    }

} // namespace Nova::Core::Asset