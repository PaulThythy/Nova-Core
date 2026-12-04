#ifndef VIRTUALFILESYSTEM_H
#define VIRTUALFILESYSTEM_H

#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Api.h"

namespace Nova::Core {

    /**
     * Registry of virtual mount points: `Name://relative/path` resolves to `<root>/relative/path`.
     *
     * Nova-Core mounts `Engine` (Nova-Core/Resources/Engine) by default. Each executable mounts
     * its own roots (`Editor`, `Samples`, ...) at startup, so the engine never hardcodes paths
     * that belong to the editor or to a game.
     *
     * Asset identity stays the virtual path (portable, serializable); call Resolve() only when
     * actually touching the filesystem.
     */
    class NV_API VirtualFileSystem final {
    public:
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

#endif // VIRTUALFILESYSTEM_H
