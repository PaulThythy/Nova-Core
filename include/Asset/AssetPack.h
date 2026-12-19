#ifndef ASSETPACK_H
#define ASSETPACK_H

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Api.h"
#include "Core/Buffer.h"

namespace Nova::Core::Asset {

    /** How the payload of a pack entry is encoded. */
    enum class AssetPackEntryType : uint8_t {
        Raw = 0,  // Source file bytes, unchanged.
        Project,  // ProjectSerializer YAML.
        Scene,    // SceneSerializer YAML.
        Mesh,     // Cooked mesh (MeshAsset::Cook): no Assimp import at load time.
        Texture,  // Encoded image file bytes (decoded by stb_image at load time).
        Shader,   // Compiled SPIR-V + reflection (ShaderAsset::Cook): no Slang compile at load time.
    };

    NOVA_API const char* AssetPackEntryTypeToString(AssetPackEntryType type);

    struct NOVA_API AssetPackEntry {
        /** Asset identity: the normalized virtual path (`Project://Meshes/a.obj`). */
        std::string m_Path;
        AssetPackEntryType m_Type = AssetPackEntryType::Raw;
        uint64_t m_Offset = 0;
        uint64_t m_Size = 0;
        /** FNV-1a of the decoded payload. */
        uint32_t m_Checksum = 0;
    };

    /**
     * Read-only archive holding every resource of a shipped game.
     *
     * Payloads and the table of contents are obfuscated with a keystream derived from the pack key
     * (`NOVA_ASSET_PACK_KEY`) and a per-pack salt, so neither file names nor contents are readable
     * from the file. This is obfuscation, not cryptographic protection: the key ships in the game.
     *
     * When a pack is active (SetActive), assets and serializers read their data from it instead of
     * the filesystem; paths stay the same virtual paths used in the editor.
     */
    class NOVA_API AssetPack {
    public:
        static constexpr const char* kFileExtension = ".npack";
        /** Entry holding the serialized Project of a game pack. */
        static constexpr const char* kProjectEntryPath = "Pack://Project.nproj";

        static std::shared_ptr<AssetPack> Open(const std::filesystem::path& file, std::string& outError);

        AssetPack(const AssetPack&) = delete;
        AssetPack& operator=(const AssetPack&) = delete;

        bool Contains(const std::filesystem::path& path) const { return Find(path) != nullptr; }
        const AssetPackEntry* Find(const std::filesystem::path& path) const;

        /** Decoded payload of `path`; fails when missing or corrupted. */
        bool Read(const std::filesystem::path& path, Buffer& outData, std::string& outError) const;
        bool ReadText(const std::filesystem::path& path, std::string& outText, std::string& outError) const;

        const std::filesystem::path& GetFilePath() const { return m_FilePath; }
        /** Entries sorted by path. */
        std::vector<const AssetPackEntry*> GetEntries() const;

        /** Pack consulted before the filesystem by assets and serializers (nullptr: filesystem only). */
        static void SetActive(std::shared_ptr<AssetPack> pack);
        static std::shared_ptr<AssetPack> GetActive();

        /** Lookup key of `path` inside a pack (canonical `Name://relative` form for virtual paths). */
        static std::string MakeKey(const std::filesystem::path& path);

    private:
        AssetPack() = default;

        std::filesystem::path m_FilePath;
        uint64_t m_Salt = 0;
        std::unordered_map<std::string, AssetPackEntry> m_Entries;

        mutable std::mutex m_StreamMutex;
        mutable std::ifstream m_Stream;
    };

    /** Builds an AssetPack file from in-memory payloads. */
    class NOVA_API AssetPackWriter {
    public:
        /** Replaces any previous entry with the same path. */
        void Add(const std::filesystem::path& path, AssetPackEntryType type, Buffer data);
        void Add(const std::filesystem::path& path, AssetPackEntryType type, std::string_view text);

        bool Contains(const std::filesystem::path& path) const;
        size_t GetEntryCount() const { return m_Entries.size(); }

        bool Write(const std::filesystem::path& file, std::string& outError) const;

    private:
        struct PendingEntry {
            AssetPackEntryType m_Type = AssetPackEntryType::Raw;
            Buffer m_Data;
        };

        std::unordered_map<std::string, PendingEntry> m_Entries;
    };

    /** Reads `path` from the active pack when it contains it, from the filesystem (mounts resolved) otherwise. */
    NOVA_API bool ReadAssetFile(const std::filesystem::path& path, Buffer& outData, std::string& outError);
    NOVA_API bool ReadAssetTextFile(const std::filesystem::path& path, std::string& outText, std::string& outError);

} // namespace Nova::Core::Asset

#endif // ASSETPACK_H