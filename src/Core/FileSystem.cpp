#include "Core/FileSystem.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>
#include <vector>

#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#elif defined(__APPLE__)
#  include <mach-o/dyld.h>
#elif defined(__linux__)
#  include <unistd.h>
#endif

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

    bool FileSystem::Exists(const std::filesystem::path& path) {
        std::error_code ec;
        return std::filesystem::exists(path, ec);
    }

    std::filesystem::path FileSystem::CurrentPath() {
        std::error_code ec;
        auto path = std::filesystem::current_path(ec);
        return ec ? std::filesystem::path{} : path;
    }

    std::filesystem::path FileSystem::ExecutableDirectory() {
        // Resolved once via OS APIs (not SDL). SDL3's SDL_GetBasePath() returns a
        // cached string that must NOT be SDL_free'd — freeing it corrupts the heap
        // and shows up later as abort/SIGSEGV during shutdown.
        static const std::filesystem::path s_Dir = []() -> std::filesystem::path {
#if defined(_WIN32)
            std::vector<wchar_t> buf(MAX_PATH);
            for (;;) {
                const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
                if (n == 0)
                    break;
                if (n < buf.size())
                    return std::filesystem::path(buf.data()).parent_path().lexically_normal();
                buf.resize(buf.size() * 2);
            }
#elif defined(__APPLE__)
            uint32_t size = 0;
            _NSGetExecutablePath(nullptr, &size);
            if (size > 0) {
                std::vector<char> buf(size);
                if (_NSGetExecutablePath(buf.data(), &size) == 0)
                    return std::filesystem::path(buf.data()).parent_path().lexically_normal();
            }
#elif defined(__linux__)
            std::vector<char> buf(1024);
            for (;;) {
                const ssize_t n = ::readlink("/proc/self/exe", buf.data(), buf.size());
                if (n < 0)
                    break;
                if (static_cast<size_t>(n) < buf.size()) {
                    buf[static_cast<size_t>(n)] = '\0';
                    return std::filesystem::path(buf.data()).parent_path().lexically_normal();
                }
                buf.resize(buf.size() * 2);
            }
#endif
            return CurrentPath();
        }();
        return s_Dir;
    }

    std::filesystem::path FileSystem::Absolute(const std::filesystem::path& path) {
        std::error_code ec;
        auto abs = std::filesystem::absolute(path, ec);
        return ec ? path : abs;
    }

    bool FileSystem::CreateDirectories(const std::filesystem::path& path) {
        std::error_code ec;
        std::filesystem::create_directories(path, ec);
        return !ec && Exists(path);
    }

    std::filesystem::file_time_type FileSystem::LastWriteTime(const std::filesystem::path& path) {
        std::filesystem::file_time_type time{};
        TryGetLastWriteTime(path, time);
        return time;
    }

    bool FileSystem::TryGetLastWriteTime(
        const std::filesystem::path& path,
        std::filesystem::file_time_type& outTime)
    {
        std::error_code ec;
        outTime = std::filesystem::last_write_time(path, ec);
        return !ec;
    }

    bool FileSystem::ReadTextFile(
        const std::filesystem::path& path,
        std::string& outText,
        std::string& outError)
    {
        std::ifstream file(path, std::ios::in | std::ios::binary);
        if (!file.is_open()) {
            outError = "Failed to open file: " + path.string();
            return false;
        }

        std::ostringstream ss;
        ss << file.rdbuf();
        outText = ss.str();
        if (outText.empty()) {
            outError = "File is empty: " + path.string();
            return false;
        }

        return true;
    }

    bool FileSystem::WriteTextFile(
        const std::filesystem::path& path,
        std::string_view text,
        std::string& outError)
    {
        if (path.has_parent_path() && !Exists(path.parent_path()) && !CreateDirectories(path.parent_path())) {
            outError = "Failed to create directory: " + path.parent_path().string();
            return false;
        }
        return WriteBinaryFile(path, text.data(), text.size(), outError);
    }

    bool FileSystem::ReadBinaryFile(
        const std::filesystem::path& path,
        Buffer& outBuffer,
        std::string& outError)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open()) {
            outError = "Failed to open file: " + path.string();
            return false;
        }

        file.seekg(0, std::ios::end);
        const auto end = file.tellg();
        file.seekg(0);
        if (end < 0) {
            outError = "Failed to read file size: " + path.string();
            return false;
        }

        const auto size = static_cast<uint64_t>(end);
        outBuffer.Allocate(size);
        if (size > 0) {
            file.read(reinterpret_cast<char*>(outBuffer.Data), static_cast<std::streamsize>(size));
            if (!file) {
                outBuffer.Release();
                outError = "Failed to read file: " + path.string();
                return false;
            }
        }

        return true;
    }

    bool FileSystem::WriteBinaryFile(
        const std::filesystem::path& path,
        const void* data,
        size_t size,
        std::string& outError)
    {
        std::ofstream file(path, std::ios::binary);
        if (!file.is_open()) {
            outError = "Failed to open file for write: " + path.string();
            return false;
        }

        if (size > 0 && data != nullptr) {
            file.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
            if (!file) {
                outError = "Failed to write file: " + path.string();
                return false;
            }
        }

        return true;
    }

    bool FileSystem::WriteBinaryFile(
        const std::filesystem::path& path,
        const Buffer& buffer,
        std::string& outError)
    {
        return WriteBinaryFile(path, buffer.Data, static_cast<size_t>(buffer.Size), outError);
    }

    void FileSystem::Mount(std::string_view name, const std::filesystem::path& root) {
        MountTable::Get().Mount(std::string(name), root);
    }

    void FileSystem::Unmount(std::string_view name) {
        MountTable::Get().Unmount(std::string(name));
    }

    bool FileSystem::IsMounted(std::string_view name) {
        return MountTable::Get().Find(std::string(name)).has_value();
    }

    std::vector<std::pair<std::string, std::filesystem::path>> FileSystem::GetMounts() {
        return MountTable::Get().List();
    }

    bool FileSystem::IsVirtualPath(const std::filesystem::path& path) {
        return Parse(path).has_value();
    }

    std::filesystem::path FileSystem::Normalize(const std::filesystem::path& path) {
        const auto parsed = Parse(path);
        if (!parsed)
            return path;
        return std::filesystem::path(parsed->m_Mount + "://" + parsed->m_Relative);
    }

    std::filesystem::path FileSystem::Resolve(const std::filesystem::path& path) {
        const auto parsed = Parse(path);
        if (!parsed)
            return path;

        const auto root = MountTable::Get().Find(parsed->m_Mount);
        if (!root)
            return path;
        return (*root / parsed->m_Relative).lexically_normal();
    }

} // namespace Nova::Core