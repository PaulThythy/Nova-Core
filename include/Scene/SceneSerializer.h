#ifndef SCENESERIALIZER_H
#define SCENESERIALIZER_H

#include <filesystem>
#include <string>
#include <vector>

#include "Api.h"
#include "Scene/Scene.h"

namespace Nova::Core::Scene {

    /**
     * Saves / loads a Scene as YAML (`.nscene`).
     *
     * Entities are written parents first (depth-first from the root), each with its UUID and its
     * parent's UUID, so the hierarchy and child order round-trip. Assets are referenced by their
     * virtual path (`Project://Meshes/a.obj`, `Engine://Primitives/Cube`), never by runtime IDs.
     */
    class NOVA_API SceneSerializer {
    public:
        static constexpr const char* kFileExtension = ".nscene";

        explicit SceneSerializer(Scene& scene) : m_Scene(scene) {}

        std::string SerializeToString() const;
        /** `path` may be virtual (`Project://Scenes/Main.nscene`): mounts are resolved. */
        bool Serialize(const std::filesystem::path& path) const;

        /** Replaces the scene content. Referenced meshes are acquired and loaded. */
        bool DeserializeFromString(const std::string& yaml);
        /** Reads from the active asset pack when it contains `path`, from the filesystem otherwise. */
        bool Deserialize(const std::filesystem::path& path);

        /** Asset paths a serialized scene depends on (procedural primitives excluded). */
        static std::vector<std::filesystem::path> CollectAssetReferences(const std::string& yaml);

    private:
        Scene& m_Scene;
    };

} // namespace Nova::Core::Scene

#endif // SCENESERIALIZER_H