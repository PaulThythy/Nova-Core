#ifndef ASSETPACKBUILDER_H
#define ASSETPACKBUILDER_H

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "Api.h"

namespace Nova::Core::Project {
    class Project;
}

namespace Nova::Core::Asset {

    struct NOVA_API AssetPackBuildReport {
        bool m_Success = false;
        std::string m_Error;
        std::vector<std::string> m_Warnings;

        uint32_t m_SceneCount = 0;
        uint32_t m_MeshCount = 0;
        uint32_t m_TextureCount = 0;
        uint32_t m_ShaderCount = 0;
        uint32_t m_RawCount = 0;
        uint64_t m_PackSize = 0;
    };

    class NOVA_API AssetPackBuilder {
    public:
        /**
         * Packs everything a shipped game needs into `outputFile`:
         * - the project (start scene, name),
         * - every file of the project asset directory: scenes, meshes (cooked), textures,
         *   stage shaders (compiled to SPIR-V), other files as raw data,
         * - the engine shaders (`Engine://Shaders`, compiled),
         * - assets referenced by a scene from outside the project (e.g. `Samples://` meshes).
         *
         * Building needs Slang and Assimp (editor side); loading the pack needs neither.
         */
        static AssetPackBuildReport BuildProject(const Project::Project& project, const std::filesystem::path& outputFile);
    };

} // namespace Nova::Core::Asset

#endif // ASSETPACKBUILDER_H