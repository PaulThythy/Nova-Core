#ifndef FILESYSTEM_H
#define FILESYSTEM_H

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Api.h"
#include "Core/Buffer.h"

namespace Nova::Core {

    /**
     * Filesystem helpers plus a registry of virtual mount points.
     *
     * Virtual paths use the form `Name://relative/path` and resolve to `<root>/relative/path`.
     * Nova-Core mounts `Engine` (Nova-Core/Resources/Engine) by default. Each executable mounts
     * its own roots (`Editor`, `Samples`, ...) at startup, so the engine never hardcodes paths
     * that belong to the editor or to a game.
     *
     * Asset identity stays the virtual path (portable, serializable); call Resolve() only when
     * actually touching the filesystem.
     */
    struct NOVA_API FileSystem {
        static bool Exists(const std::filesystem::path& path);

        static std::filesystem::path CurrentPath();
        /** Directory containing the running executable (stable; independent of the working directory). */
        static std::filesystem::path ExecutableDirectory();
        static std::filesystem::path Absolute(const std::filesystem::path& path);

        static bool CreateDirectories(const std::filesystem::path& path);

        /** Returns default-constructed time on failure. */
        static std::filesystem::file_time_type LastWriteTime(const std::filesystem::path& path);

        static bool TryGetLastWriteTime(
            const std::filesystem::path& path,
            std::filesystem::file_time_type& outTime);

        static bool ReadTextFile(
            const std::filesystem::path& path,
            std::string& outText,
            std::string& outError);

        static bool ReadBinaryFile(
            const std::filesystem::path& path,
            Buffer& outBuffer,
            std::string& outError);

        static bool WriteBinaryFile(
            const std::filesystem::path& path,
            const void* data,
            size_t size,
            std::string& outError);

        static bool WriteBinaryFile(
            const std::filesystem::path& path,
            const Buffer& buffer,
            std::string& outError);

        /** Creates missing parent directories. */
        static bool WriteTextFile(
            const std::filesystem::path& path,
            std::string_view text,
            std::string& outError);

        /** Mount (or remount) `name` on `root`. `root` is made absolute. */
        static void Mount(std::string_view name, const std::filesystem::path& root);
        static void Unmount(std::string_view name);
        static bool IsMounted(std::string_view name);

        /** Mounted roots, sorted by name. */
        static std::vector<std::pair<std::string, std::filesystem::path>> GetMounts();

        /** True for `Name://...` paths (also accepts `Name:/...`, as produced by path normalization). */
        static bool IsVirtualPath(const std::filesystem::path& path);

        /** Canonical `Name://relative` form of a virtual path; other paths are returned unchanged. */
        static std::filesystem::path Normalize(const std::filesystem::path& path);

        /** Filesystem path of a virtual path, or `path` unchanged when it is not virtual or not mounted. */
        static std::filesystem::path Resolve(const std::filesystem::path& path);
    };

} // namespace Nova::Core

#endif // FILESYSTEM_H