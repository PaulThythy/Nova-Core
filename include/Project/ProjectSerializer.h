#ifndef PROJECTSERIALIZER_H
#define PROJECTSERIALIZER_H

#include <filesystem>
#include <string>

#include "Api.h"
#include "Project/Project.h"

namespace Nova::Core::Project {

    /** Saves / loads a ProjectDesc as YAML (`.nproj`). */
    class NOVA_API ProjectSerializer {
    public:
        explicit ProjectSerializer(Project& project) : m_Project(project) {}

        std::string SerializeToString() const;
        bool Serialize(const std::filesystem::path& path) const;

        bool DeserializeFromString(const std::string& yaml);
        bool Deserialize(const std::filesystem::path& path);

    private:
        Project& m_Project;
    };

} // namespace Nova::Core::Project

#endif // PROJECTSERIALIZER_H