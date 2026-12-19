#ifndef MESHASSET_H
#define MESHASSET_H

#include <filesystem>
#include <memory>
#include <string>

#include "Api.h"
#include "Asset/Asset.h"
#include "Core/Buffer.h"
#include "Renderer/RHI/RHI_Mesh.h"

namespace Nova::Core::Asset::Assets {

    enum class MeshPrimitive {
        Unknown = 0,
        Plane,
        Cube,
        Sphere,
        Cylinder,
        Capsule,
        Torus
    };

    /**
     * Stable AssetIDs for engine mesh primitives (reserved UUID range).
     * External meshes (obj/fbx/…) get a random UUID via GenerateUUID().
     */
    namespace PrimitiveMeshAssetID {
        constexpr UUID Cube     = 1;
        constexpr UUID Sphere   = 2;
        constexpr UUID Cylinder = 3;
        constexpr UUID Capsule  = 4;
        constexpr UUID Torus    = 5;
        constexpr UUID Plane    = 6;
    }

    struct NOVA_API MeshAssetDesc {
        // Cube
        float m_HalfExtent = 0.5f;

        // Sphere / Cylinder / Capsule
        float m_Radius = 0.5f;

        // Cylinder / Capsule
        float m_Height = 1.0f;

        // Sphere
        int m_LatitudeSegments = 16;
        int m_LongitudeSegments = 32;

        // Cylinder / Capsule
        int m_RadialSegments = 32;
        int m_HeightSegments = 1;

        // Capsule
        int m_HemisphereRings = 8;

        // Torus
        float m_MinorRadius = 0.2f; // tube radius
        float m_MajorRadius = 0.5f; // distance from center to tube center
        int m_MajorSegments = 32; // segments around the major radius
        int m_MinorSegments = 16; // segments around the minor radius

        /** Number of levels in the AABB tree (1 = single root AABB, 2 = one subdivision, etc.). */
        uint32_t m_AABBTreeDepth = 4;
    };

    class NOVA_API MeshAsset final : public Asset {
    public:
        /**
         * `Engine://Primitives/<Name>` gets the primitive's fixed AssetID (stable across runs);
         * any other path (meshes loaded from files) gets a random one.
         */
        MeshAsset(std::filesystem::path path, MeshAssetDesc desc = {});

        /** Fixed AssetID of an engine primitive, kInvalidUUID for MeshPrimitive::Unknown. */
        static UUID GetPrimitiveAssetID(MeshPrimitive primitive);

        /** True for `Engine://Primitives/<Name>`: generated procedurally, never read from disk or a pack. */
        static bool IsPrimitivePath(const std::filesystem::path& path) { return IsEnginePrimitivePath(path, nullptr); }

        /** True for mesh file formats (AssetFileFormat::Obj, Fbx, Gltf, …). */
        static bool IsSupportedFileExtension(const std::filesystem::path& path) {
            return Asset::IsSupportedFileExtension(path, AssetType::Mesh);
        }

        /** Imports a mesh file with Assimp, merging every sub-mesh into one. */
        static std::shared_ptr<Renderer::RHI::RHI_Mesh> ImportFromFile(const std::filesystem::path& file, std::string& outError);

        /** Binary form stored in asset packs (raw vertex / index arrays). */
        static bool Cook(const Renderer::RHI::RHI_Mesh& mesh, Buffer& outData);
        static std::shared_ptr<Renderer::RHI::RHI_Mesh> LoadCooked(const Buffer& data, std::string& outError);

        bool Load() override;
        bool Reload() override;
        bool IsLoaded() const override { return m_Loaded; }

        MeshPrimitive GetPrimitive() const { return m_Primitive; }
        const MeshAssetDesc& GetDesc() const { return m_Desc; }

        std::shared_ptr<Renderer::RHI::RHI_Mesh> GetCPUMesh() const { return m_CPUMesh; }

    private:
        bool LoadFromPath();
        bool LoadPrimitive(MeshPrimitive primitive);
        bool LoadFromFile();
        bool LoadFromPack();

        static bool IsEnginePrimitivePath(const std::filesystem::path& path, std::string* outName);
        static MeshPrimitive PrimitiveFromName(const std::string& name);
        static UUID UUIDForMeshPath(const std::filesystem::path& path);

        MeshAssetDesc m_Desc;
        MeshPrimitive m_Primitive = MeshPrimitive::Unknown;

        std::shared_ptr<Renderer::RHI::RHI_Mesh> m_CPUMesh;
        bool m_Loaded = false;
    };

} // namespace Nova::Core::Asset::Assets

#endif // MESHASSET_H