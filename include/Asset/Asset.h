#ifndef ASSET_H
#define ASSET_H

#include <cstdint>
#include <filesystem>

#include "Api.h"
#include "Core/FileSystem.h"
#include "Core/UUID.h"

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

	/**
	 * File formats the engine can load as assets. The extension and owning AssetType
	 * live with the enum (see AssetFileFormatExtension / AssetFileFormatType).
	 */
	enum class AssetFileFormat : uint8_t {
		Unknown = 0,

		// Mesh (Assimp)
		Obj,
		Fbx,
		Gltf,
		Glb,
		Dae,
		ThreeDS, // .3ds
		Blend,
		Ply,
		Stl,
		X,
		Md5Mesh,
		Off,

		// Texture (stb_image)
		Png,
		Jpg,
		Jpeg,
		Tga,
		Bmp,
		Psd,
		Gif,
		Hdr,
		Pic,

		// Shader (Slang)
		Slang,
	};

	/** Extension with leading '.', or "" for Unknown. */
	NOVA_API const char* AssetFileFormatExtension(AssetFileFormat format);
	/** Asset type that loads this format, or Unknown. */
	NOVA_API AssetType AssetFileFormatType(AssetFileFormat format);
	/** Format matching `path`'s extension (case-insensitive), or Unknown. */
	NOVA_API AssetFileFormat AssetFileFormatFromPath(const std::filesystem::path& path);

	// TODO: add:
	/*
	enum class AssetState { Unloaded, Loading, Ready, Failed };
	*/

	class NOVA_API Asset {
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
		std::filesystem::path GetResolvedPath() const { return FileSystem::Resolve(m_Path); }

		/** True if `path` uses a file format owned by `type` (see AssetFileFormat). */
		static bool IsSupportedFileExtension(const std::filesystem::path& path, AssetType type);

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
