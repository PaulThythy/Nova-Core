#ifndef ASSET_H
#define ASSET_H

#include <filesystem>

#include "Api.h"
#include "Core/UUID.h"
#include "Core/VirtualFileSystem.h"

namespace Nova::Core::Asset {

	enum class AssetType {
		Unknown = 0,
		Texture,
		Mesh,
		Material,
		Shader,
		Audio,
		Script
	};

	// TODO: add:
	/*
	enum class AssetState { Unloaded, Loading, Ready, Failed };
	*/

	class NV_API Asset {
	public:
		/** Assets get a random UUID unless the engine provides a fixed one (e.g. primitive meshes). */
		Asset(AssetType type, std::filesystem::path path, UUID uuid = GenerateUUID())
			: m_UUID(uuid), m_Type(type), m_Path(std::move(path)) {}
		virtual ~Asset() = default;

		UUID GetUUID() const { return m_UUID; }
		AssetType GetType() const { return m_Type; }
		/** Asset identity: a virtual path (`Engine://...`) or an absolute filesystem path. */
		const std::filesystem::path& GetPath() const { return m_Path; }
		/** Filesystem location of the asset source (mounts resolved). */
		std::filesystem::path GetResolvedPath() const { return VirtualFileSystem::Resolve(m_Path); }

		/** Load or compile asset data into memory (idempotent if already ready). */
		virtual bool Load() = 0;
		/** Force reload / recompile from source. */
		virtual bool Reload() = 0;
		virtual bool IsLoaded() const = 0;

	protected:
		UUID m_UUID = kInvalidUUID;
		AssetType m_Type;
		std::filesystem::path m_Path;
	};

} // Nova::Core::Asset

#endif // ASSET_H