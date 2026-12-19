#include "Asset/AssetPack.h"

#include <algorithm>
#include <cstring>
#include <random>

#include "Core/FileSystem.h"

#ifndef NOVA_ASSET_PACK_KEY
#define NOVA_ASSET_PACK_KEY 0x9E3779B97F4A7C15ull
#endif

namespace Nova::Core::Asset {

    namespace {

        constexpr uint32_t kPackMagic = 0x4B50564E; // 'NVPK'
        constexpr uint32_t kPackVersion = 1;
        constexpr uint64_t kPackKey = NOVA_ASSET_PACK_KEY;
        constexpr uint64_t kTocDomain = 0x434F545F4B504E56ull;

        /** Fixed-size file header, stored in clear. Offsets are absolute file offsets. */
        struct PackHeader {
            uint32_t m_Magic = kPackMagic;
            uint32_t m_Version = kPackVersion;
            uint64_t m_Salt = 0;
            uint64_t m_TocOffset = 0;
            uint64_t m_TocSize = 0;
            uint32_t m_EntryCount = 0;
            uint32_t m_TocChecksum = 0;
        };
        static_assert(sizeof(PackHeader) == 40);

        uint64_t SplitMix64(uint64_t& state) {
            uint64_t z = (state += 0x9E3779B97F4A7C15ull);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            return z ^ (z >> 31);
        }

        uint64_t Fnv1a64(std::string_view s) {
            uint64_t h = 0xCBF29CE484222325ull;
            for (unsigned char c : s) {
                h ^= c;
                h *= 0x100000001B3ull;
            }
            return h;
        }

        uint32_t Fnv1a32(const uint8_t* data, uint64_t size) {
            uint32_t h = 0x811C9DC5u;
            for (uint64_t i = 0; i < size; ++i) {
                h ^= data[i];
                h *= 0x01000193u;
            }
            return h;
        }

        /** Symmetric: applying it twice with the same seed restores the data. */
        void ApplyKeystream(uint8_t* data, uint64_t size, uint64_t seed) {
            uint64_t state = seed;
            for (uint64_t i = 0; i < size; i += 8) {
                const uint64_t k = SplitMix64(state);
                const uint64_t n = std::min<uint64_t>(8, size - i);
                for (uint64_t j = 0; j < n; ++j)
                    data[i + j] ^= static_cast<uint8_t>(k >> (8 * j));
            }
        }

        uint64_t EntrySeed(uint64_t salt, std::string_view key) {
            uint64_t state = kPackKey ^ salt ^ Fnv1a64(key);
            return SplitMix64(state);
        }

        uint64_t TocSeed(uint64_t salt) {
            uint64_t state = kPackKey ^ salt ^ kTocDomain;
            return SplitMix64(state);
        }

        template <typename T>
        void Append(std::vector<uint8_t>& out, const T& value) {
            const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
            out.insert(out.end(), bytes, bytes + sizeof(T));
        }

        struct ByteReader {
            const uint8_t* m_Data = nullptr;
            uint64_t m_Size = 0;
            uint64_t m_Pos = 0;

            template <typename T>
            bool Read(T& out) {
                if (m_Pos + sizeof(T) > m_Size)
                    return false;
                std::memcpy(&out, m_Data + m_Pos, sizeof(T));
                m_Pos += sizeof(T);
                return true;
            }

            bool ReadString(std::string& out, uint32_t length) {
                if (m_Pos + length > m_Size)
                    return false;
                out.assign(reinterpret_cast<const char*>(m_Data + m_Pos), length);
                m_Pos += length;
                return true;
            }
        };

        std::mutex g_ActiveMutex;
        std::shared_ptr<AssetPack> g_ActivePack;

    } // namespace

    const char* AssetPackEntryTypeToString(AssetPackEntryType type) {
        switch (type) {
        case AssetPackEntryType::Raw:     return "Raw";
        case AssetPackEntryType::Project: return "Project";
        case AssetPackEntryType::Scene:   return "Scene";
        case AssetPackEntryType::Mesh:    return "Mesh";
        case AssetPackEntryType::Texture: return "Texture";
        case AssetPackEntryType::Shader:  return "Shader";
        }
        return "Unknown";
    }

    std::string AssetPack::MakeKey(const std::filesystem::path& path) {
        // string(), not generic_string(): libstdc++ collapses the "//" of `Name://`.
        if (FileSystem::IsVirtualPath(path))
            return FileSystem::Normalize(path).string();
        return path.lexically_normal().generic_string();
    }

    // -------------------------------------------------------------------------
    // AssetPack
    // -------------------------------------------------------------------------

    std::shared_ptr<AssetPack> AssetPack::Open(const std::filesystem::path& file, std::string& outError) {
        std::shared_ptr<AssetPack> pack(new AssetPack());
        pack->m_FilePath = FileSystem::Absolute(file).lexically_normal();
        pack->m_Stream.open(pack->m_FilePath, std::ios::binary);
        if (!pack->m_Stream.is_open()) {
            outError = "Failed to open asset pack: " + file.string();
            return nullptr;
        }

        PackHeader header{};
        if (!pack->m_Stream.read(reinterpret_cast<char*>(&header), sizeof(header)) || header.m_Magic != kPackMagic) {
            outError = "Not a Nova asset pack: " + file.string();
            return nullptr;
        }
        if (header.m_Version != kPackVersion) {
            outError = "Unsupported asset pack version " + std::to_string(header.m_Version) + ": " + file.string();
            return nullptr;
        }

        std::vector<uint8_t> toc(static_cast<size_t>(header.m_TocSize));
        pack->m_Stream.seekg(static_cast<std::streamoff>(header.m_TocOffset));
        if (!toc.empty() && !pack->m_Stream.read(reinterpret_cast<char*>(toc.data()), static_cast<std::streamsize>(toc.size()))) {
            outError = "Truncated asset pack: " + file.string();
            return nullptr;
        }

        ApplyKeystream(toc.data(), toc.size(), TocSeed(header.m_Salt));
        if (Fnv1a32(toc.data(), toc.size()) != header.m_TocChecksum) {
            outError = "Corrupted asset pack (table of contents), or pack built with another key: " + file.string();
            return nullptr;
        }

        ByteReader reader{ toc.data(), toc.size() };
        for (uint32_t i = 0; i < header.m_EntryCount; ++i) {
            AssetPackEntry entry;
            uint8_t type = 0;
            uint32_t pathLength = 0;
            if (!reader.Read(type) || !reader.Read(entry.m_Offset) || !reader.Read(entry.m_Size) ||
                !reader.Read(entry.m_Checksum) || !reader.Read(pathLength) || !reader.ReadString(entry.m_Path, pathLength)) {
                outError = "Corrupted asset pack (entry " + std::to_string(i) + "): " + file.string();
                return nullptr;
            }
            entry.m_Type = static_cast<AssetPackEntryType>(type);
            std::string key = entry.m_Path;
            pack->m_Entries.emplace(std::move(key), std::move(entry));
        }

        pack->m_Salt = header.m_Salt;
        return pack;
    }

    const AssetPackEntry* AssetPack::Find(const std::filesystem::path& path) const {
        auto it = m_Entries.find(MakeKey(path));
        return it != m_Entries.end() ? &it->second : nullptr;
    }

    bool AssetPack::Read(const std::filesystem::path& path, Buffer& outData, std::string& outError) const {
        const AssetPackEntry* entry = Find(path);
        if (!entry) {
            outError = "Asset pack has no entry for: " + path.generic_string();
            return false;
        }

        outData.Allocate(entry->m_Size);
        if (entry->m_Size > 0) {
            std::lock_guard lock(m_StreamMutex);
            m_Stream.clear();
            m_Stream.seekg(static_cast<std::streamoff>(entry->m_Offset));
            if (!m_Stream.read(reinterpret_cast<char*>(outData.Data), static_cast<std::streamsize>(entry->m_Size))) {
                outData.Release();
                outError = "Failed to read asset pack entry: " + entry->m_Path;
                return false;
            }
        }

        ApplyKeystream(outData.Data, outData.Size, EntrySeed(m_Salt, entry->m_Path));
        if (Fnv1a32(outData.Data, outData.Size) != entry->m_Checksum) {
            outData.Release();
            outError = "Corrupted asset pack entry: " + entry->m_Path;
            return false;
        }
        return true;
    }

    bool AssetPack::ReadText(const std::filesystem::path& path, std::string& outText, std::string& outError) const {
        Buffer data;
        if (!Read(path, data, outError))
            return false;
        outText.assign(reinterpret_cast<const char*>(data.Data), static_cast<size_t>(data.Size));
        return true;
    }

    std::vector<const AssetPackEntry*> AssetPack::GetEntries() const {
        std::vector<const AssetPackEntry*> entries;
        entries.reserve(m_Entries.size());
        for (const auto& [key, entry] : m_Entries)
            entries.push_back(&entry);
        std::sort(entries.begin(), entries.end(),
            [](const AssetPackEntry* a, const AssetPackEntry* b) { return a->m_Path < b->m_Path; });
        return entries;
    }

    void AssetPack::SetActive(std::shared_ptr<AssetPack> pack) {
        std::lock_guard lock(g_ActiveMutex);
        g_ActivePack = std::move(pack);
    }

    std::shared_ptr<AssetPack> AssetPack::GetActive() {
        std::lock_guard lock(g_ActiveMutex);
        return g_ActivePack;
    }

    // -------------------------------------------------------------------------
    // AssetPackWriter
    // -------------------------------------------------------------------------

    void AssetPackWriter::Add(const std::filesystem::path& path, AssetPackEntryType type, Buffer data) {
        m_Entries[AssetPack::MakeKey(path)] = PendingEntry{ type, std::move(data) };
    }

    void AssetPackWriter::Add(const std::filesystem::path& path, AssetPackEntryType type, std::string_view text) {
        Buffer data(text.size());
        if (!text.empty())
            std::memcpy(data.Data, text.data(), text.size());
        Add(path, type, std::move(data));
    }

    bool AssetPackWriter::Contains(const std::filesystem::path& path) const {
        return m_Entries.contains(AssetPack::MakeKey(path));
    }

    bool AssetPackWriter::Write(const std::filesystem::path& file, std::string& outError) const {
        if (file.has_parent_path() && !FileSystem::CreateDirectories(file.parent_path())) {
            outError = "Failed to create directory: " + file.parent_path().string();
            return false;
        }

        std::ofstream os(file, std::ios::binary | std::ios::trunc);
        if (!os.is_open()) {
            outError = "Failed to open asset pack for write: " + file.string();
            return false;
        }

        PackHeader header{};
        header.m_Salt = std::random_device{}() | (static_cast<uint64_t>(std::random_device{}()) << 32);
        header.m_EntryCount = static_cast<uint32_t>(m_Entries.size());
        os.write(reinterpret_cast<const char*>(&header), sizeof(header));

        // Sorted for reproducible layouts (modulo the salt).
        std::vector<const std::pair<const std::string, PendingEntry>*> sorted;
        sorted.reserve(m_Entries.size());
        for (const auto& entry : m_Entries)
            sorted.push_back(&entry);
        std::sort(sorted.begin(), sorted.end(), [](auto* a, auto* b) { return a->first < b->first; });

        std::vector<uint8_t> toc;
        uint64_t offset = sizeof(PackHeader);
        Buffer scratch;
        for (const auto* item : sorted) {
            const std::string& key = item->first;
            const PendingEntry& pending = item->second;

            scratch = pending.m_Data;
            const uint32_t checksum = Fnv1a32(scratch.Data, scratch.Size);
            ApplyKeystream(scratch.Data, scratch.Size, EntrySeed(header.m_Salt, key));
            if (scratch.Size > 0)
                os.write(reinterpret_cast<const char*>(scratch.Data), static_cast<std::streamsize>(scratch.Size));

            Append(toc, static_cast<uint8_t>(pending.m_Type));
            Append(toc, offset);
            Append(toc, scratch.Size);
            Append(toc, checksum);
            Append(toc, static_cast<uint32_t>(key.size()));
            toc.insert(toc.end(), key.begin(), key.end());

            offset += scratch.Size;
        }

        header.m_TocOffset = offset;
        header.m_TocSize = toc.size();
        header.m_TocChecksum = Fnv1a32(toc.data(), toc.size());
        ApplyKeystream(toc.data(), toc.size(), TocSeed(header.m_Salt));
        os.write(reinterpret_cast<const char*>(toc.data()), static_cast<std::streamsize>(toc.size()));

        os.seekp(0);
        os.write(reinterpret_cast<const char*>(&header), sizeof(header));

        if (!os) {
            outError = "Failed to write asset pack: " + file.string();
            return false;
        }
        return true;
    }

    // -------------------------------------------------------------------------
    // Pack-or-filesystem reads
    // -------------------------------------------------------------------------

    bool ReadAssetFile(const std::filesystem::path& path, Buffer& outData, std::string& outError) {
        if (auto pack = AssetPack::GetActive(); pack && pack->Contains(path))
            return pack->Read(path, outData, outError);
        return FileSystem::ReadBinaryFile(FileSystem::Resolve(path), outData, outError);
    }

    bool ReadAssetTextFile(const std::filesystem::path& path, std::string& outText, std::string& outError) {
        if (auto pack = AssetPack::GetActive(); pack && pack->Contains(path))
            return pack->ReadText(path, outText, outError);
        return FileSystem::ReadTextFile(FileSystem::Resolve(path), outText, outError);
    }

} // namespace Nova::Core::Asset