#include "Asset/Assets/MeshAsset.h"

#include <cstring>

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include "Asset/AssetPack.h"
#include "Core/Log.h"

#include "Renderer/RHI/RHI_Mesh.h"

namespace Nova::Core::Asset::Assets {

    namespace {
        constexpr const char* kEngineScheme = "Engine:";
        constexpr const char* kPrimitiveFolder = "Primitives/";

        constexpr uint32_t kCookedMeshMagic = 0x534D564E; // 'NVMS'
        constexpr uint32_t kCookedMeshVersion = 1;

        struct CookedMeshHeader {
            uint32_t m_Magic = kCookedMeshMagic;
            uint32_t m_Version = kCookedMeshVersion;
            uint32_t m_VertexStride = sizeof(Math::Vertex);
            uint32_t m_VertexCount = 0;
            uint32_t m_IndexCount = 0;
        };
    }

    MeshAsset::MeshAsset(std::filesystem::path path, MeshAssetDesc desc)
        : Asset(AssetType::Mesh, path, UUIDForMeshPath(path)), m_Desc(std::move(desc)) {}

    UUID MeshAsset::GetPrimitiveAssetID(MeshPrimitive primitive) {
        // Must stay in [1, kEngineReservedUUIDEnd) and never change once assigned.
        switch (primitive) {
        case MeshPrimitive::Cube:     return PrimitiveMeshAssetID::Cube;
        case MeshPrimitive::Sphere:   return PrimitiveMeshAssetID::Sphere;
        case MeshPrimitive::Cylinder: return PrimitiveMeshAssetID::Cylinder;
        case MeshPrimitive::Capsule:  return PrimitiveMeshAssetID::Capsule;
        case MeshPrimitive::Torus:    return PrimitiveMeshAssetID::Torus;
        case MeshPrimitive::Plane:    return PrimitiveMeshAssetID::Plane;
        default:                      return kInvalidUUID;
        }
    }

    UUID MeshAsset::UUIDForMeshPath(const std::filesystem::path& path) {
        std::string name;
        if (!IsEnginePrimitivePath(path, &name))
            return GenerateUUID();

        // Only the canonical URI owns the fixed ID: variants (e.g. a "?..." suffix) are separate
        // AssetManager entries and must not share it.
        const UUID id = GetPrimitiveAssetID(PrimitiveFromName(name));
        const bool canonical = path.generic_string().ends_with(std::string(kPrimitiveFolder) + name);
        return (id != kInvalidUUID && canonical) ? id : GenerateUUID();
    }

    bool MeshAsset::Load() {
        if (m_Loaded && m_CPUMesh)
            return true;

        m_CPUMesh.reset();
        m_Primitive = MeshPrimitive::Unknown;

        if (!LoadFromPath()) {
            NOVA_LOG_WARN(("MeshAsset load failed: " + m_Path.generic_string()).c_str());
            return false;
        }

        m_Loaded = true;
        return true;
    }

    bool MeshAsset::Reload() {
        m_Loaded = false;
        return Load();
    }

    bool MeshAsset::IsEnginePrimitivePath(const std::filesystem::path& path, std::string* outName) {
        const std::string p = path.generic_string();
        const size_t enginePos = p.find(kEngineScheme);
        if (enginePos == std::string::npos)
            return false;

        const size_t primPos = p.find(kPrimitiveFolder, enginePos);
        if (primPos == std::string::npos)
            return false;

        std::string name = p.substr(primPos + std::string(kPrimitiveFolder).size());
        if (auto slash = name.find('/'); slash != std::string::npos)
            name = name.substr(0, slash);
        if (auto q = name.find('?'); q != std::string::npos)
            name = name.substr(0, q);

        if (outName)
            *outName = std::move(name);

        return true;
    }

    MeshPrimitive MeshAsset::PrimitiveFromName(const std::string& name) {
        if (name == "Plane")    return MeshPrimitive::Plane;
        if (name == "Cube")     return MeshPrimitive::Cube;
        if (name == "Sphere")   return MeshPrimitive::Sphere;
        if (name == "Cylinder") return MeshPrimitive::Cylinder;
        if (name == "Capsule")  return MeshPrimitive::Capsule;
        if (name == "Torus")    return MeshPrimitive::Torus;
        return MeshPrimitive::Unknown;
    }

    bool MeshAsset::LoadFromPath() {
        std::string primitiveName;
        if (IsEnginePrimitivePath(m_Path, &primitiveName)) {
            m_Primitive = PrimitiveFromName(primitiveName);
            if (m_Primitive == MeshPrimitive::Unknown) {
                NOVA_LOG_WARN(("MeshAsset: unknown primitive '" + primitiveName + "'").c_str());
                return false;
            }
            return LoadPrimitive(m_Primitive);
        }

        if (auto pack = AssetPack::GetActive(); pack && pack->Contains(m_Path))
            return LoadFromPack();
        return LoadFromFile();
    }

    bool MeshAsset::LoadFromFile() {
        std::string error;
        m_CPUMesh = ImportFromFile(GetResolvedPath(), error);
        if (!m_CPUMesh) {
            NOVA_LOG_WARN(("MeshAsset import failed for '" + m_Path.generic_string() + "': " + error).c_str());
            return false;
        }
        return true;
    }

    bool MeshAsset::LoadFromPack() {
        auto pack = AssetPack::GetActive();
        const AssetPackEntry* entry = pack ? pack->Find(m_Path) : nullptr;
        if (!entry || entry->m_Type != AssetPackEntryType::Mesh) {
            NOVA_LOG_WARN(("MeshAsset: '" + m_Path.generic_string() + "' is not a cooked mesh in the asset pack").c_str());
            return false;
        }

        Buffer data;
        std::string error;
        if (pack->Read(m_Path, data, error))
            m_CPUMesh = LoadCooked(data, error);
        if (!m_CPUMesh) {
            NOVA_LOG_WARN(("MeshAsset: " + error).c_str());
            return false;
        }
        return true;
    }

    bool MeshAsset::Cook(const Renderer::RHI::RHI_Mesh& mesh, Buffer& outData) {
        CookedMeshHeader header{};
        header.m_VertexCount = mesh.GetVertexCount();
        header.m_IndexCount = mesh.GetIndexCount();

        const uint64_t vertexBytes = static_cast<uint64_t>(header.m_VertexCount) * sizeof(Math::Vertex);
        const uint64_t indexBytes = static_cast<uint64_t>(header.m_IndexCount) * sizeof(uint32_t);
        outData.Allocate(sizeof(header) + vertexBytes + indexBytes);

        uint8_t* dst = outData.Data;
        std::memcpy(dst, &header, sizeof(header));
        dst += sizeof(header);
        if (vertexBytes > 0)
            std::memcpy(dst, mesh.GetVertices(), static_cast<size_t>(vertexBytes));
        dst += vertexBytes;
        if (indexBytes > 0)
            std::memcpy(dst, mesh.GetIndices(), static_cast<size_t>(indexBytes));
        return true;
    }

    std::shared_ptr<Renderer::RHI::RHI_Mesh> MeshAsset::LoadCooked(const Buffer& data, std::string& outError) {
        CookedMeshHeader header{};
        if (data.Size < sizeof(header)) {
            outError = "cooked mesh is truncated";
            return nullptr;
        }
        std::memcpy(&header, data.Data, sizeof(header));
        if (header.m_Magic != kCookedMeshMagic || header.m_Version != kCookedMeshVersion ||
            header.m_VertexStride != sizeof(Math::Vertex)) {
            outError = "cooked mesh has an incompatible format";
            return nullptr;
        }

        const uint64_t vertexBytes = static_cast<uint64_t>(header.m_VertexCount) * sizeof(Math::Vertex);
        const uint64_t indexBytes = static_cast<uint64_t>(header.m_IndexCount) * sizeof(uint32_t);
        if (data.Size != sizeof(header) + vertexBytes + indexBytes) {
            outError = "cooked mesh size mismatch";
            return nullptr;
        }

        Buffer vertices(vertexBytes);
        Buffer indices(indexBytes);
        const uint8_t* src = data.Data + sizeof(header);
        if (vertexBytes > 0)
            std::memcpy(vertices.Data, src, static_cast<size_t>(vertexBytes));
        if (indexBytes > 0)
            std::memcpy(indices.Data, src + vertexBytes, static_cast<size_t>(indexBytes));
        return std::make_shared<Renderer::RHI::RHI_Mesh>(std::move(vertices), std::move(indices));
    }

    std::shared_ptr<Renderer::RHI::RHI_Mesh> MeshAsset::ImportFromFile(const std::filesystem::path& file, std::string& outError) {
        Assimp::Importer importer;
        // Nova Vulkan pipelines use CLOCKWISE front faces (see VK_PipelineCache).
        // Assimp / OBJ are typically CCW — FlipWindingOrder matches engine culling.
        const unsigned int flags =
            aiProcess_Triangulate |
            aiProcess_GenSmoothNormals |
            aiProcess_CalcTangentSpace |
            aiProcess_JoinIdenticalVertices |
            aiProcess_ImproveCacheLocality |
            aiProcess_PreTransformVertices |
            aiProcess_FlipUVs |
            aiProcess_FlipWindingOrder;

        const aiScene* scene = importer.ReadFile(file.string(), flags);
        if (!scene || !scene->mRootNode || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) || scene->mNumMeshes == 0) {
            const char* err = importer.GetErrorString();
            outError = std::string("Assimp: ") + (err && err[0] ? err : "unknown error");
            return nullptr;
        }

        std::vector<Math::Vertex> vertices;
        std::vector<uint32_t> indices;

        // Same per-corner colors as engine primitives (RHI_Mesh) when a file has no vertex colors.
        const glm::vec3 triColors[3] = {
            { 1.0f, 1.0f, 0.0f }, // yellow
            { 1.0f, 0.0f, 1.0f }, // magenta
            { 0.0f, 1.0f, 1.0f }  // cyan
        };

        auto makeVertex = [](const aiMesh* mesh, unsigned int i, const glm::vec3& color) {
            Math::Vertex vertex{};

            vertex.m_Position = {
                mesh->mVertices[i].x,
                mesh->mVertices[i].y,
                mesh->mVertices[i].z
            };

            if (mesh->HasNormals()) {
                vertex.m_Normal = {
                    mesh->mNormals[i].x,
                    mesh->mNormals[i].y,
                    mesh->mNormals[i].z
                };
            }

            if (mesh->mTextureCoords[0]) {
                vertex.m_TexCoord = {
                    mesh->mTextureCoords[0][i].x,
                    mesh->mTextureCoords[0][i].y
                };
            }

            vertex.m_Color = color;

            if (mesh->HasTangentsAndBitangents()) {
                vertex.m_Tangent = {
                    mesh->mTangents[i].x,
                    mesh->mTangents[i].y,
                    mesh->mTangents[i].z
                };
                vertex.m_Bitangent = {
                    mesh->mBitangents[i].x,
                    mesh->mBitangents[i].y,
                    mesh->mBitangents[i].z
                };
            }

            return vertex;
        };

        for (unsigned int meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex) {
            const aiMesh* mesh = scene->mMeshes[meshIndex];
            if (!mesh)
                continue;

            const bool hasVertexColors = mesh->HasVertexColors(0);

            if (hasVertexColors) {
                const uint32_t baseVertex = static_cast<uint32_t>(vertices.size());
                vertices.reserve(vertices.size() + mesh->mNumVertices);

                for (unsigned int i = 0; i < mesh->mNumVertices; ++i) {
                    vertices.push_back(makeVertex(mesh, i, {
                        mesh->mColors[0][i].r,
                        mesh->mColors[0][i].g,
                        mesh->mColors[0][i].b
                    }));
                }

                for (unsigned int f = 0; f < mesh->mNumFaces; ++f) {
                    const aiFace& face = mesh->mFaces[f];
                    if (face.mNumIndices != 3)
                        continue;

                    indices.push_back(baseVertex + face.mIndices[0]);
                    indices.push_back(baseVertex + face.mIndices[1]);
                    indices.push_back(baseVertex + face.mIndices[2]);
                }
            } else {
                // Duplicate vertices per triangle corner so each face gets yellow/magenta/cyan.
                vertices.reserve(vertices.size() + mesh->mNumFaces * 3u);
                indices.reserve(indices.size() + mesh->mNumFaces * 3u);

                for (unsigned int f = 0; f < mesh->mNumFaces; ++f) {
                    const aiFace& face = mesh->mFaces[f];
                    if (face.mNumIndices != 3)
                        continue;

                    const uint32_t base = static_cast<uint32_t>(vertices.size());
                    for (unsigned int c = 0; c < 3; ++c) {
                        vertices.push_back(makeVertex(mesh, face.mIndices[c], triColors[c]));
                        indices.push_back(base + c);
                    }
                }
            }
        }

        if (vertices.empty() || indices.empty()) {
            outError = "no geometry";
            return nullptr;
        }

        return std::make_shared<Renderer::RHI::RHI_Mesh>(std::move(vertices), std::move(indices));
    }

    bool MeshAsset::LoadPrimitive(MeshPrimitive primitive) {
        using Nova::Core::Renderer::RHI::RHI_Mesh;

        switch (primitive) {
        case MeshPrimitive::Plane:
            m_CPUMesh = RHI_Mesh::CreatePlane();
            break;
        case MeshPrimitive::Cube:
            m_CPUMesh = RHI_Mesh::CreateCube(m_Desc.m_HalfExtent);
            break;
        case MeshPrimitive::Sphere:
            m_CPUMesh = RHI_Mesh::CreateSphere(
                m_Desc.m_Radius,
                m_Desc.m_LatitudeSegments,
                m_Desc.m_LongitudeSegments);
            break;
        case MeshPrimitive::Cylinder:
            m_CPUMesh = RHI_Mesh::CreateCylinder(
                m_Desc.m_Radius,
                m_Desc.m_Height,
                m_Desc.m_RadialSegments,
                m_Desc.m_HeightSegments);
            break;
        case MeshPrimitive::Capsule:
            m_CPUMesh = RHI_Mesh::CreateCapsule(
                m_Desc.m_Radius,
                m_Desc.m_Height,
                m_Desc.m_RadialSegments,
                m_Desc.m_HeightSegments,
                m_Desc.m_HemisphereRings);
            break;
        case MeshPrimitive::Torus:
            m_CPUMesh = RHI_Mesh::CreateTorus(
                m_Desc.m_MajorRadius,
                m_Desc.m_MinorRadius,
                m_Desc.m_MajorSegments,
                m_Desc.m_MinorSegments);
            break;
        default:
            return false;
        }

        return static_cast<bool>(m_CPUMesh);
    }

} // namespace Nova::Core::Asset::Assets