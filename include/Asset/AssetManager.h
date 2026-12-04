#ifndef ASSETMANAGER_H
#define ASSETMANAGER_H

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>

#include "Api.h"
#include "AssetHandle.h"
#include "Asset.h"
#include "Core/Assert.h"
#include "Core/FileSystem.h"
#include "Core/UUID.h"
#include "Core/VirtualFileSystem.h"

namespace Nova::Core::Asset {

	class NV_API AssetManager final {
	public:
		static AssetManager& Get() {
			static AssetManager s_Instance;
			return s_Instance;
		}

		/** Create or return a cached handle for `path`. Does not load data — call Load. */
		template<typename T, typename... Args>
		AssetHandle<T> Acquire(const std::filesystem::path& path, Args&&... args) {
			static_assert(std::is_base_of_v<Asset, T>, "Acquire<T>: T must derive from Asset");

			const std::filesystem::path normalizedPath = NormalizePath(path);
			const std::string key = PathKey(normalizedPath);

			std::lock_guard<std::mutex> lock(m_Mutex);

			if (auto it = m_IdByPath.find(key); it != m_IdByPath.end()) {
				const UUID id = it->second;
				if (auto itA = m_AssetsById.find(id); itA != m_AssetsById.end()) {
					if (std::dynamic_pointer_cast<T>(itA->second))
						return AssetHandle<T>{ id };

					NV_ASSERT_MSG(false, "AssetManager::Acquire requested the same path with a different asset type.");
					return AssetHandle<T>{};
				}
			}

			auto asset = std::make_shared<T>(normalizedPath, std::forward<Args>(args)...);
			const UUID id = asset->GetUUID();
			m_AssetsById[id] = asset;
			m_IdByPath[key] = id;

			return AssetHandle<T>{ id };
		}

		template <typename T>
		std::shared_ptr<T> GetAsset(AssetHandle<T> handle) const {
			static_assert(std::is_base_of_v<Asset, T>, "GetAsset<T>: T must derive from Asset");
			if (!handle)
				return nullptr;

			std::lock_guard<std::mutex> lock(m_Mutex);
			auto it = m_AssetsById.find(handle.GetUUID());
			if (it == m_AssetsById.end())
				return nullptr;
			return std::dynamic_pointer_cast<T>(it->second);
		}

		template <typename T>
		bool Load(AssetHandle<T> handle) {
			auto asset = GetAsset(handle);
			return asset && asset->Load();
		}

		template <typename T>
		bool Reload(AssetHandle<T> handle) {
			auto asset = GetAsset(handle);
			return asset && asset->Reload();
		}

		/** Acquire + Load. Returns the asset even when loading failed: check IsLoaded(). */
		template<typename T, typename... Args>
		std::shared_ptr<T> AcquireAndLoad(const std::filesystem::path& path, Args&&... args) {
			auto handle = Acquire<T>(path, std::forward<Args>(args)...);
			Load(handle);
			return GetAsset(handle);
		}

		// TODO: Acquire by UUID

	private:
		/**
		 * Virtual paths (`Engine://...`, `Editor://...`) stay virtual so the asset identity does not
		 * depend on where the executable runs; assets resolve them through VirtualFileSystem on load.
		 */
		static std::filesystem::path NormalizePath(const std::filesystem::path& p) {
			if (VirtualFileSystem::IsVirtualPath(p))
				return VirtualFileSystem::Normalize(p);
			return FileSystem::Absolute(p).lexically_normal();
		}

		static std::string PathKey(const std::filesystem::path& p) {
			std::string s = p.generic_string();
#if defined(_WIN32)
			std::transform(s.begin(), s.end(), s.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
#endif
			return s;
		}

		mutable std::mutex m_Mutex;
		std::unordered_map<UUID, std::shared_ptr<Asset>> m_AssetsById;
		std::unordered_map<std::string, UUID> m_IdByPath;
	};

} // Nova::Core::Asset

#endif // ASSETMANAGER_H