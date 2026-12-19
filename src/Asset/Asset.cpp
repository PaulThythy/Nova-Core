#include "Asset/Asset.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace Nova::Core::Asset {

	namespace {

		struct FormatEntry {
			AssetFileFormat m_Format = AssetFileFormat::Unknown;
			AssetType m_Type = AssetType::Unknown;
			const char* m_Extension = "";
		};

		// Single source of truth: enum value ↔ extension ↔ owning asset type.
		constexpr FormatEntry kFormats[] = {
			{ AssetFileFormat::Obj,     AssetType::Mesh,    ".obj" },
			{ AssetFileFormat::Fbx,     AssetType::Mesh,    ".fbx" },
			{ AssetFileFormat::Gltf,    AssetType::Mesh,    ".gltf" },
			{ AssetFileFormat::Glb,     AssetType::Mesh,    ".glb" },
			{ AssetFileFormat::Dae,     AssetType::Mesh,    ".dae" },
			{ AssetFileFormat::ThreeDS, AssetType::Mesh,    ".3ds" },
			{ AssetFileFormat::Blend,   AssetType::Mesh,    ".blend" },
			{ AssetFileFormat::Ply,     AssetType::Mesh,    ".ply" },
			{ AssetFileFormat::Stl,     AssetType::Mesh,    ".stl" },
			{ AssetFileFormat::X,       AssetType::Mesh,    ".x" },
			{ AssetFileFormat::Md5Mesh, AssetType::Mesh,    ".md5mesh" },
			{ AssetFileFormat::Off,     AssetType::Mesh,    ".off" },

			{ AssetFileFormat::Png,     AssetType::Texture, ".png" },
			{ AssetFileFormat::Jpg,     AssetType::Texture, ".jpg" },
			{ AssetFileFormat::Jpeg,    AssetType::Texture, ".jpeg" },
			{ AssetFileFormat::Tga,     AssetType::Texture, ".tga" },
			{ AssetFileFormat::Bmp,     AssetType::Texture, ".bmp" },
			{ AssetFileFormat::Psd,     AssetType::Texture, ".psd" },
			{ AssetFileFormat::Gif,     AssetType::Texture, ".gif" },
			{ AssetFileFormat::Hdr,     AssetType::Texture, ".hdr" },
			{ AssetFileFormat::Pic,     AssetType::Texture, ".pic" },

			{ AssetFileFormat::Slang,   AssetType::Shader,  ".slang" },
		};

		const FormatEntry* FindByFormat(AssetFileFormat format) {
			for (const FormatEntry& entry : kFormats) {
				if (entry.m_Format == format)
					return &entry;
			}
			return nullptr;
		}

		std::string LowerExtension(const std::filesystem::path& path) {
			std::string ext = path.extension().string();
			std::transform(ext.begin(), ext.end(), ext.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return ext;
		}

	} // namespace

	const char* AssetFileFormatExtension(AssetFileFormat format) {
		if (const FormatEntry* entry = FindByFormat(format))
			return entry->m_Extension;
		return "";
	}

	AssetType AssetFileFormatType(AssetFileFormat format) {
		if (const FormatEntry* entry = FindByFormat(format))
			return entry->m_Type;
		return AssetType::Unknown;
	}

	AssetFileFormat AssetFileFormatFromPath(const std::filesystem::path& path) {
		const std::string ext = LowerExtension(path);
		if (ext.empty())
			return AssetFileFormat::Unknown;
		for (const FormatEntry& entry : kFormats) {
			if (ext == entry.m_Extension)
				return entry.m_Format;
		}
		return AssetFileFormat::Unknown;
	}

	bool Asset::IsSupportedFileExtension(const std::filesystem::path& path, AssetType type) {
		const AssetFileFormat format = AssetFileFormatFromPath(path);
		return format != AssetFileFormat::Unknown && AssetFileFormatType(format) == type;
	}

} // namespace Nova::Core::Asset
