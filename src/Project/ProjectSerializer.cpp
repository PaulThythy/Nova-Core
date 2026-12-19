#include "Project/ProjectSerializer.h"

#include "Core/FileSystem.h"
#include "Core/Log.h"
#include "Serialization/YAMLConversions.h"

namespace Nova::Core::Project {

    using Serialization::Read;

    std::string ProjectSerializer::SerializeToString() const {
        const ProjectDesc& config = m_Project.GetConfig();

        YAML::Emitter out;
        out << YAML::BeginMap;
        out << YAML::Key << "Project" << YAML::Value << YAML::BeginMap;
        out << YAML::Key << "Name" << YAML::Value << config.m_Name;
        out << YAML::Key << "StartScene" << YAML::Value << config.m_StartScene;
        out << YAML::Key << "AssetDirectory" << YAML::Value << config.m_AssetDirectory;
        out << YAML::EndMap;
        out << YAML::EndMap;
        return out.c_str();
    }

    bool ProjectSerializer::Serialize(const std::filesystem::path& path) const {
        std::string error;
        if (!FileSystem::WriteTextFile(path, SerializeToString(), error)) {
            NOVA_LOG_ERROR(("ProjectSerializer: " + error).c_str());
            return false;
        }
        return true;
    }

    bool ProjectSerializer::DeserializeFromString(const std::string& yaml) {
        try {
            const YAML::Node data = YAML::Load(yaml);
            const YAML::Node node = data["Project"];
            if (!node || !node.IsMap()) {
                NOVA_LOG_ERROR("ProjectSerializer: not a Nova project (missing 'Project' key).");
                return false;
            }

            ProjectDesc config;
            config.m_Name = Read(node, "Name", config.m_Name);
            config.m_StartScene = Read<std::string>(node, "StartScene", "");
            config.m_AssetDirectory = Read<std::string>(node, "AssetDirectory", config.m_AssetDirectory.generic_string());
            m_Project.GetConfig() = std::move(config);
        } catch (const YAML::Exception& e) {
            NOVA_LOG_ERROR((std::string("ProjectSerializer: invalid YAML: ") + e.what()).c_str());
            return false;
        }
        return true;
    }

    bool ProjectSerializer::Deserialize(const std::filesystem::path& path) {
        std::string text;
        std::string error;
        if (!FileSystem::ReadTextFile(path, text, error)) {
            NOVA_LOG_ERROR(("ProjectSerializer: " + error).c_str());
            return false;
        }
        return DeserializeFromString(text);
    }

} // namespace Nova::Core::Project