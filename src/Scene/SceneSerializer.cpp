#include "Scene/SceneSerializer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>

#include "Asset/AssetManager.h"
#include "Asset/AssetPack.h"
#include "Asset/Assets/MeshAsset.h"
#include "Core/FileSystem.h"
#include "Core/Log.h"
#include "Math/Camera.h"
#include "Math/Light.h"
#include "Renderer/RHI/RHI_ShaderUniforms.h"
#include "Scene/Components/CameraComponent.h"
#include "Scene/Components/IDComponent.h"
#include "Scene/Components/LightComponent.h"
#include "Scene/Components/MeshComponent.h"
#include "Scene/Components/MeshRendererComponent.h"
#include "Scene/Components/NameComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Serialization/YAMLConversions.h"

namespace Nova::Core::Scene {

    using namespace Components;
    using Asset::AssetManager;
    using Asset::Assets::MeshAsset;
    using Asset::Assets::MeshAssetDesc;
    using Renderer::RHI::MaterialGPU;
    using Serialization::Read;

    namespace {

        constexpr int kSceneFormatVersion = 1;

        enum class FieldKind { Float, Vec3, Int };

        struct MaterialField {
            const char* m_Key;
            FieldKind m_Kind;
            size_t m_Offset;
        };

#define NOVA_MATERIAL_FIELD(name, kind) MaterialField{ #name, FieldKind::kind, offsetof(MaterialGPU, m_##name) }
        const std::array kMaterialFields = {
            NOVA_MATERIAL_FIELD(Base, Float),
            NOVA_MATERIAL_FIELD(BaseColor, Vec3),
            NOVA_MATERIAL_FIELD(DiffuseRoughness, Float),
            NOVA_MATERIAL_FIELD(Metalness, Float),
            NOVA_MATERIAL_FIELD(MetalColor, Vec3),
            NOVA_MATERIAL_FIELD(Specular, Float),
            NOVA_MATERIAL_FIELD(SpecularColor, Vec3),
            NOVA_MATERIAL_FIELD(SpecularRoughness, Float),
            NOVA_MATERIAL_FIELD(SpecularIOR, Float),
            NOVA_MATERIAL_FIELD(SpecularAnisotropy, Float),
            NOVA_MATERIAL_FIELD(SpecularRotation, Float),
            NOVA_MATERIAL_FIELD(Transmission, Float),
            NOVA_MATERIAL_FIELD(TransmissionColor, Vec3),
            NOVA_MATERIAL_FIELD(Subsurface, Float),
            NOVA_MATERIAL_FIELD(SubsurfaceColor, Vec3),
            NOVA_MATERIAL_FIELD(SubsurfaceRadius, Vec3),
            NOVA_MATERIAL_FIELD(SubsurfaceScale, Float),
            NOVA_MATERIAL_FIELD(SubsurfaceAnisotropy, Float),
            NOVA_MATERIAL_FIELD(Sheen, Float),
            NOVA_MATERIAL_FIELD(SheenColor, Vec3),
            NOVA_MATERIAL_FIELD(SheenRoughness, Float),
            NOVA_MATERIAL_FIELD(Coat, Float),
            NOVA_MATERIAL_FIELD(CoatColor, Vec3),
            NOVA_MATERIAL_FIELD(CoatRoughness, Float),
            NOVA_MATERIAL_FIELD(CoatAnisotropy, Float),
            NOVA_MATERIAL_FIELD(CoatRotation, Float),
            NOVA_MATERIAL_FIELD(CoatIOR, Float),
            NOVA_MATERIAL_FIELD(CoatAffectColor, Float),
            NOVA_MATERIAL_FIELD(CoatAffectRoughness, Float),
            NOVA_MATERIAL_FIELD(Emission, Float),
            NOVA_MATERIAL_FIELD(EmissionColor, Vec3),
            NOVA_MATERIAL_FIELD(Opacity, Vec3),
            NOVA_MATERIAL_FIELD(ThinWalled, Int),
            NOVA_MATERIAL_FIELD(IsOpaque, Int),
        };
#undef NOVA_MATERIAL_FIELD

        template <typename T>
        T LoadField(const MaterialGPU& material, size_t offset) {
            T value{};
            std::memcpy(&value, reinterpret_cast<const std::byte*>(&material) + offset, sizeof(T));
            return value;
        }

        template <typename T>
        void StoreField(MaterialGPU& material, size_t offset, const T& value) {
            std::memcpy(reinterpret_cast<std::byte*>(&material) + offset, &value, sizeof(T));
        }

        const char* LightTypeToString(Math::LightType type) {
            switch (type) {
            case Math::LightType::Directional: return "Directional";
            case Math::LightType::Point:       return "Point";
            case Math::LightType::Spot:        return "Spot";
            }
            return "Directional";
        }

        Math::LightType LightTypeFromString(const std::string& type) {
            if (type == "Point") return Math::LightType::Point;
            if (type == "Spot")  return Math::LightType::Spot;
            return Math::LightType::Directional;
        }

        // ---------------------------------------------------------------------
        // Write
        // ---------------------------------------------------------------------

        void SerializeMaterial(YAML::Emitter& out, const MaterialGPU& material) {
            out << YAML::BeginMap;
            for (const MaterialField& field : kMaterialFields) {
                out << YAML::Key << field.m_Key << YAML::Value;
                switch (field.m_Kind) {
                case FieldKind::Float: out << LoadField<float>(material, field.m_Offset); break;
                case FieldKind::Vec3:  out << LoadField<glm::vec3>(material, field.m_Offset); break;
                case FieldKind::Int:   out << LoadField<int>(material, field.m_Offset); break;
                }
            }
            out << YAML::EndMap;
        }

        void SerializeEntity(YAML::Emitter& out, const Scene& scene, entt::entity entity, UUID parentId) {
            const entt::registry& registry = scene.GetRegistry();

            out << YAML::BeginMap;
            out << YAML::Key << "Entity" << YAML::Value << registry.get<IDComponent>(entity).m_ID;
            if (parentId != kInvalidUUID)
                out << YAML::Key << "Parent" << YAML::Value << parentId;

            if (const auto* nc = registry.try_get<NameComponent>(entity)) {
                out << YAML::Key << "NameComponent" << YAML::Value << YAML::BeginMap;
                out << YAML::Key << "Name" << YAML::Value << nc->m_Name;
                out << YAML::EndMap;
            }

            if (const auto* tc = registry.try_get<TransformComponent>(entity)) {
                out << YAML::Key << "TransformComponent" << YAML::Value << YAML::BeginMap;
                out << YAML::Key << "Translation" << YAML::Value << tc->m_Translation;
                out << YAML::Key << "Rotation" << YAML::Value << tc->m_Rotation;
                out << YAML::Key << "Scale" << YAML::Value << tc->m_Scale;
                out << YAML::EndMap;
            }

            if (const auto* cc = registry.try_get<CameraComponent>(entity); cc && cc->m_Camera) {
                const Math::Camera& camera = *cc->m_Camera;
                out << YAML::Key << "CameraComponent" << YAML::Value << YAML::BeginMap;
                out << YAML::Key << "Primary" << YAML::Value << cc->m_IsPrimary;
                out << YAML::Key << "Camera" << YAML::Value << YAML::BeginMap;
                out << YAML::Key << "LookFrom" << YAML::Value << camera.m_LookFrom;
                out << YAML::Key << "LookAt" << YAML::Value << camera.m_LookAt;
                out << YAML::Key << "Up" << YAML::Value << camera.m_Up;
                out << YAML::Key << "FOV" << YAML::Value << camera.m_FOV;
                out << YAML::Key << "AspectRatio" << YAML::Value << camera.m_AspectRatio;
                out << YAML::Key << "NearPlane" << YAML::Value << camera.m_NearPlane;
                out << YAML::Key << "FarPlane" << YAML::Value << camera.m_FarPlane;
                out << YAML::Key << "Perspective" << YAML::Value << camera.m_IsPerspective;
                out << YAML::EndMap;
                out << YAML::EndMap;
            }

            if (const auto* lc = registry.try_get<LightComponent>(entity); lc && lc->m_Light) {
                const Math::Light& light = *lc->m_Light;
                out << YAML::Key << "LightComponent" << YAML::Value << YAML::BeginMap;
                out << YAML::Key << "Type" << YAML::Value << LightTypeToString(light.m_Type);
                out << YAML::Key << "Color" << YAML::Value << light.m_Color;
                out << YAML::Key << "Intensity" << YAML::Value << light.m_Intensity;
                out << YAML::Key << "CastShadows" << YAML::Value << light.m_LightShadow;
                out << YAML::Key << "Range" << YAML::Value << light.m_Range;
                out << YAML::Key << "InnerCone" << YAML::Value << light.m_InnerCone;
                out << YAML::Key << "OuterCone" << YAML::Value << light.m_OuterCone;
                out << YAML::Key << "ShadowBiasConstant" << YAML::Value << light.m_ShadowBiasConstant;
                out << YAML::Key << "ShadowBiasSlope" << YAML::Value << light.m_ShadowBiasSlope;
                out << YAML::Key << "ShadowNormalBias" << YAML::Value << light.m_ShadowNormalBias;
                out << YAML::EndMap;
            }

            if (const auto* mc = registry.try_get<MeshComponent>(entity)) {
                if (auto mesh = AssetManager::Get().GetAsset(mc->m_Mesh)) {
                    out << YAML::Key << "MeshComponent" << YAML::Value << YAML::BeginMap;
                    out << YAML::Key << "Mesh" << YAML::Value << mesh->GetPath();
                    out << YAML::Key << "AABBTreeDepth" << YAML::Value << mc->m_AABBTreeDepth;
                    out << YAML::EndMap;
                } else {
                    NOVA_LOG_WARN("SceneSerializer: MeshComponent without a registered mesh asset is not saved.");
                }
            }

            if (const auto* mrc = registry.try_get<MeshRendererComponent>(entity)) {
                out << YAML::Key << "MeshRendererComponent" << YAML::Value << YAML::BeginMap;
                out << YAML::Key << "Material" << YAML::Value;
                SerializeMaterial(out, mrc->m_Material);
                out << YAML::EndMap;
            }

            out << YAML::EndMap;
        }

        void SerializeSubtree(YAML::Emitter& out, const Scene& scene, entt::entity entity, UUID parentId) {
            const auto* id = scene.GetRegistry().try_get<IDComponent>(entity);
            if (!id) {
                NOVA_LOG_WARN("SceneSerializer: entity without IDComponent skipped (with its children).");
                return;
            }

            SerializeEntity(out, scene, entity, parentId);
            for (entt::entity child : scene.GetChildren(entity))
                SerializeSubtree(out, scene, child, id->m_ID);
        }

        // ---------------------------------------------------------------------
        // Read
        // ---------------------------------------------------------------------

        MaterialGPU DeserializeMaterial(const YAML::Node& node) {
            MaterialGPU material{};
            if (!node)
                return material;
            for (const MaterialField& field : kMaterialFields) {
                switch (field.m_Kind) {
                case FieldKind::Float:
                    StoreField(material, field.m_Offset, Read(node, field.m_Key, LoadField<float>(material, field.m_Offset)));
                    break;
                case FieldKind::Vec3:
                    StoreField(material, field.m_Offset, Read(node, field.m_Key, LoadField<glm::vec3>(material, field.m_Offset)));
                    break;
                case FieldKind::Int:
                    StoreField(material, field.m_Offset, Read(node, field.m_Key, LoadField<int>(material, field.m_Offset)));
                    break;
                }
            }
            return material;
        }

        void DeserializeEntity(Scene& scene, const YAML::Node& node) {
            entt::registry& registry = scene.GetRegistry();

            UUID id = Read<UUID>(node, "Entity", kInvalidUUID);
            if (id == kInvalidUUID || scene.GetEntityByUUID(id) != entt::null)
                id = GenerateUUID();

            const std::string name = Read<std::string>(node["NameComponent"], "Name", "Entity");
            const entt::entity entity = scene.CreateEntity(id, name);

            // Parent before adding the transform: ParentEntity keeps the world pose of entities that
            // already have one, which would rewrite the serialized local transform.
            if (const UUID parentId = Read<UUID>(node, "Parent", kInvalidUUID); parentId != kInvalidUUID) {
                const entt::entity parent = scene.GetEntityByUUID(parentId);
                if (parent == entt::null)
                    NOVA_LOG_WARN(("SceneSerializer: unknown parent for entity '" + name + "'").c_str());
                else
                    scene.ParentEntity(entity, parent);
            }

            if (const YAML::Node tc = node["TransformComponent"]) {
                registry.emplace<TransformComponent>(entity,
                    Read(tc, "Translation", glm::vec3(0.0f)),
                    Read(tc, "Rotation", glm::vec3(0.0f)),
                    Read(tc, "Scale", glm::vec3(1.0f)));
            }

            if (const YAML::Node cc = node["CameraComponent"]) {
                auto camera = std::make_shared<Math::Camera>();
                const YAML::Node cam = cc["Camera"];
                camera->m_LookFrom = Read(cam, "LookFrom", camera->m_LookFrom);
                camera->m_LookAt = Read(cam, "LookAt", camera->m_LookAt);
                camera->m_Up = Read(cam, "Up", camera->m_Up);
                camera->m_FOV = Read(cam, "FOV", camera->m_FOV);
                camera->m_AspectRatio = Read(cam, "AspectRatio", camera->m_AspectRatio);
                camera->m_NearPlane = Read(cam, "NearPlane", camera->m_NearPlane);
                camera->m_FarPlane = Read(cam, "FarPlane", camera->m_FarPlane);
                camera->m_IsPerspective = Read(cam, "Perspective", camera->m_IsPerspective);
                registry.emplace<CameraComponent>(entity, camera, Read(cc, "Primary", false));
            }

            if (const YAML::Node lc = node["LightComponent"]) {
                auto light = std::make_shared<Math::Light>();
                light->m_Type = LightTypeFromString(Read<std::string>(lc, "Type", "Directional"));
                light->m_Color = Read(lc, "Color", light->m_Color);
                light->m_Intensity = Read(lc, "Intensity", light->m_Intensity);
                light->m_LightShadow = Read(lc, "CastShadows", light->m_LightShadow);
                light->m_Range = Read(lc, "Range", light->m_Range);
                light->m_InnerCone = Read(lc, "InnerCone", light->m_InnerCone);
                light->m_OuterCone = Read(lc, "OuterCone", light->m_OuterCone);
                light->m_ShadowBiasConstant = Read(lc, "ShadowBiasConstant", light->m_ShadowBiasConstant);
                light->m_ShadowBiasSlope = Read(lc, "ShadowBiasSlope", light->m_ShadowBiasSlope);
                light->m_ShadowNormalBias = Read(lc, "ShadowNormalBias", light->m_ShadowNormalBias);
                registry.emplace<LightComponent>(entity, light);
            }

            if (const YAML::Node mc = node["MeshComponent"]) {
                const std::string meshPath = Read<std::string>(mc, "Mesh", "");
                const uint32_t depth = Read<uint32_t>(mc, "AABBTreeDepth", MeshAssetDesc{}.m_AABBTreeDepth);
                if (!meshPath.empty()) {
                    auto handle = AssetManager::Get().Acquire<MeshAsset>(meshPath, MeshAssetDesc{ .m_AABBTreeDepth = depth });
                    if (!AssetManager::Get().Load(handle))
                        NOVA_LOG_WARN(("SceneSerializer: failed to load mesh '" + meshPath + "'").c_str());

                    // Kept even when loading failed so re-saving the scene does not drop the reference.
                    auto& meshComponent = registry.emplace<MeshComponent>(entity, handle);
                    if (meshComponent.m_AABBTreeDepth != depth) {
                        meshComponent.m_AABBTreeDepth = depth;
                        meshComponent.RebuildAABBTree();
                    }
                }
            }

            if (const YAML::Node mrc = node["MeshRendererComponent"])
                registry.emplace<MeshRendererComponent>(entity, DeserializeMaterial(mrc["Material"]));
        }

    } // namespace

    std::string SceneSerializer::SerializeToString() const {
        YAML::Emitter out;
        out << YAML::BeginMap;
        out << YAML::Key << "Scene" << YAML::Value << m_Scene.GetName();
        out << YAML::Key << "Version" << YAML::Value << kSceneFormatVersion;

        const entt::registry& registry = m_Scene.GetRegistry();
        const entt::entity mainCamera = m_Scene.GetMainCamera();
        if (registry.valid(mainCamera)) {
            if (const auto* id = registry.try_get<IDComponent>(mainCamera))
                out << YAML::Key << "MainCamera" << YAML::Value << id->m_ID;
        }

        out << YAML::Key << "Entities" << YAML::Value << YAML::BeginSeq;
        for (entt::entity child : m_Scene.GetChildren(m_Scene.GetRootEntity()))
            SerializeSubtree(out, m_Scene, child, kInvalidUUID);
        out << YAML::EndSeq;

        out << YAML::EndMap;
        return out.c_str();
    }

    bool SceneSerializer::Serialize(const std::filesystem::path& path) const {
        std::string error;
        if (!FileSystem::WriteTextFile(FileSystem::Resolve(path), SerializeToString(), error)) {
            NOVA_LOG_ERROR(("SceneSerializer: " + error).c_str());
            return false;
        }
        return true;
    }

    bool SceneSerializer::DeserializeFromString(const std::string& yaml) {
        try {
            const YAML::Node data = YAML::Load(yaml);
            if (!data.IsMap() || !data["Scene"]) {
                NOVA_LOG_ERROR("SceneSerializer: not a Nova scene (missing 'Scene' key).");
                return false;
            }

            const int version = Read(data, "Version", kSceneFormatVersion);
            if (version > kSceneFormatVersion)
                NOVA_LOG_WARN(("SceneSerializer: scene format v" + std::to_string(version) + " is newer than supported").c_str());

            m_Scene.Clear();
            m_Scene.SetName(data["Scene"].as<std::string>());

            if (const YAML::Node entities = data["Entities"]; entities && entities.IsSequence()) {
                for (const YAML::Node& node : entities)
                    DeserializeEntity(m_Scene, node);
            }

            entt::entity mainCamera = m_Scene.GetEntityByUUID(Read<UUID>(data, "MainCamera", kInvalidUUID));
            if (mainCamera == entt::null) {
                for (auto [entity, cc] : m_Scene.GetRegistry().view<CameraComponent>().each()) {
                    if (cc.m_IsPrimary) {
                        mainCamera = entity;
                        break;
                    }
                }
            }
            m_Scene.SetMainCamera(mainCamera);
        } catch (const YAML::Exception& e) {
            NOVA_LOG_ERROR((std::string("SceneSerializer: invalid YAML: ") + e.what()).c_str());
            return false;
        }
        return true;
    }

    bool SceneSerializer::Deserialize(const std::filesystem::path& path) {
        std::string text;
        std::string error;
        if (!Asset::ReadAssetTextFile(path, text, error)) {
            NOVA_LOG_ERROR(("SceneSerializer: " + error).c_str());
            return false;
        }
        return DeserializeFromString(text);
    }

    std::vector<std::filesystem::path> SceneSerializer::CollectAssetReferences(const std::string& yaml) {
        std::vector<std::filesystem::path> references;
        try {
            const YAML::Node data = YAML::Load(yaml);
            const YAML::Node entities = data["Entities"];
            if (!entities || !entities.IsSequence())
                return references;

            for (const YAML::Node& node : entities) {
                const std::string mesh = Read<std::string>(node["MeshComponent"], "Mesh", "");
                if (mesh.empty() || MeshAsset::IsPrimitivePath(mesh))
                    continue;
                if (std::find(references.begin(), references.end(), std::filesystem::path(mesh)) == references.end())
                    references.emplace_back(mesh);
            }
        } catch (const YAML::Exception& e) {
            NOVA_LOG_WARN((std::string("SceneSerializer: invalid YAML: ") + e.what()).c_str());
        }
        return references;
    }

} // namespace Nova::Core::Scene