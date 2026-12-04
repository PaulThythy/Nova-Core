#include "Core/VirtualFileSystem.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <mutex>
#include <optional>

#include "Core/FileSystem.h"

namespace Nova::Core {

    namespace {

        struct ParsedVirtualPath {
            std::string m_Mount;
            std::string m_Relative;
        };

        bool IsMountNameChar(char c) {
            return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-';
        }

        // Mount names are at least two characters so `C:/...` stays a Windows drive path.
        std::optional<ParsedVirtualPath> Parse(const std::filesystem::path& path) {
            const std::string s = path.generic_string();
            const size_t colon = s.find(':');
            if (colon == std::string::npos || colon < 2 || colon + 1 >= s.size() || s[colon + 1] != '/')
                return std::nullopt;
            if (!std::all_of(s.begin(), s.begin() + static_cast<std::ptrdiff_t>(colon), IsMountNameChar))
                return std::nullopt;

            size_t relativeStart = colon + 1;
            while (relativeStart < s.size() && s[relativeStart] == '/')
                ++relativeStart;

            return ParsedVirtualPath{ s.substr(0, colon), s.substr(relativeStart) };
        }

        class MountTable {
        public:
            static MountTable& Get() {
                static MountTable s_Instance;
                return s_Instance;
            }

            void Mount(std::string name, std::filesystem::path root) {
                std::lock_guard lock(m_Mutex);
                m_Mounts[std::move(name)] = FileSystem::Absolute(root).lexically_normal();
            }

            void Unmount(const std::string& name) {
                std::lock_guard lock(m_Mutex);
                m_Mounts.erase(name);
            }

            std::optional<std::filesystem::path> Find(const std::string& name) const {
                std::lock_guard lock(m_Mutex);
                if (auto it = m_Mounts.find(name); it != m_Mounts.end())
                    return it->second;
                return std::nullopt;
            }

            std::vector<std::pair<std::string, std::filesystem::path>> List() const {
                std::lock_guard lock(m_Mutex);
                return { m_Mounts.begin(), m_Mounts.end() };
            }

        private:
            MountTable() {
                m_Mounts["Engine"] = std::filesystem::path(NOVA_CORE_ROOT_DIR) / "Resources" / "Engine";
            }

            mutable std::mutex m_Mutex;
            std::map<std::string, std::filesystem::path> m_Mounts;
        };

    } // namespace

    void VirtualFileSystem::Mount(std::string_view name, const std::filesystem::path& root) {
        MountTable::Get().Mount(std::string(name), root);
    }

    void VirtualFileSystem::Unmount(std::string_view name) {
        MountTable::Get().Unmount(std::string(name));
    }

    bool VirtualFileSystem::IsMounted(std::string_view name) {
        return MountTable::Get().Find(std::string(name)).has_value();
    }

    std::vector<std::pair<std::string, std::filesystem::path>> VirtualFileSystem::GetMounts() {
        return MountTable::Get().List();
    }

    bool VirtualFileSystem::IsVirtualPath(const std::filesystem::path& path) {
        return Parse(path).has_value();
    }

    std::filesystem::path VirtualFileSystem::Normalize(const std::filesystem::path& path) {
        const auto parsed = Parse(path);
        if (!parsed)
            return path;
        return std::filesystem::path(parsed->m_Mount + "://" + parsed->m_Relative);
    }

    std::filesystem::path VirtualFileSystem::Resolve(const std::filesystem::path& path) {
        const auto parsed = Parse(path);
        if (!parsed)
            return path;

        const auto root = MountTable::Get().Find(parsed->m_Mount);
        if (!root)
            return path;
        return (*root / parsed->m_Relative).lexically_normal();
    }

} // namespace Nova::Core
