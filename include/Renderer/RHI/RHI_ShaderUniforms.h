#ifndef RHI_SHADERUNIFORMS_H
#define RHI_SHADERUNIFORMS_H
/**
 * CPU mirrors of engine shader types (NovaUniforms.slang).
 *
 * Shaders declare `ParameterBlock<NovaEngine> nova;` with no [[vk::binding]]: Slang
 * reflection assigns the descriptor set/space and the per-resource bindings. The engine
 * never hardcodes set/binding indices; it resolves them at runtime from the reflection
 * (RHI_ProgramReflection) using the stable reflection names below.
 */

#include <glm/glm.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>

#include "Api.h"
#include "Renderer/RHI/RHI_GpuBuffer.h"

namespace Nova::Core::Renderer::RHI {

    static constexpr uint32_t MAX_LIGHTS = 16;
    static constexpr uint32_t MAX_SHADOW_MAPS = 4;
    static constexpr uint32_t SHADOW_MAP_RESOLUTION = 2048;
    /** Half-extent of the directional light ortho frustum (world units). Smaller = sharper shadows. */
    static constexpr float SHADOW_DIR_ORTHO_HALF_EXTENT = 10.0f;
    /** Initial element counts of `nova.instances` / `nova.materials`; grow them with EnsureGpuBufferCapacity. */
    static constexpr uint32_t INITIAL_INSTANCE_CAPACITY = 16384;
    static constexpr uint32_t INITIAL_MATERIAL_CAPACITY = 256;

    // Stable reflection names for the engine resources declared in NovaUniforms.slang
    // (`ParameterBlock<NovaEngine> nova;`). The descriptor set and binding for each are
    // assigned by Slang reflection and looked up by these names at runtime.
    // `frame` is a push constant (not a descriptor) — see FrameUniforms below.
    namespace EngineResourceName {
        inline constexpr const char* SceneUniforms = "nova.scene.uniforms";
        inline constexpr const char* Lights        = "nova.scene.lights";
        inline constexpr const char* Material      = "nova.material";
        inline constexpr const char* ShadowMaps    = "nova.shadowMaps";
        inline constexpr const char* ShadowSampler = "nova.shadowSampler";
        inline constexpr const char* Instances     = "nova.instances";
        inline constexpr const char* Materials     = "nova.materials";
    }

    /**
     * Per-frame globals (time, resolution, inputs). Vulkan push constants (std430 layout).
     * Uploaded via vkCmdPushConstants every ApplyParameters when the shader reflects them.
     * Must stay within the Vulkan minimum maxPushConstantsSize (128 bytes).
     */
    struct NOVA_API FrameUniforms {
        alignas(16) glm::vec3 m_Resolution{ 0.0f, 0.0f, 0.0f };
        alignas(4)  float     m_PadAfterRes{ 0.0f };
        alignas(4)  float     m_Time{ 0.0f };
        alignas(4)  float     m_TimeDelta{ 0.0f };
        alignas(4)  float     m_FrameRate{ 0.0f };
        alignas(4)  int       m_Frame{ 0 };
        alignas(4)  int       m_PadAfterFrame{ 0 };
        alignas(16) glm::vec4 m_Mouse{ 0.0f, 0.0f, 0.0f, 0.0f };
        alignas(16) glm::vec4 m_Date{ 0.0f, 0.0f, 0.0f, 0.0f };
    };
    static_assert(sizeof(FrameUniforms) <= 128, "FrameUniforms exceeds Vulkan min maxPushConstantsSize");

    /** Camera matrices + world-space position (`CameraGPU` in NovaUniforms.slang). */
    struct NOVA_API CameraGPU {
        alignas(16) glm::mat4 m_View{ 1.0f };
        alignas(16) glm::mat4 m_Proj{ 1.0f };
        alignas(16) glm::mat4 m_ViewProj{ 1.0f };
        alignas(16) glm::mat4 m_InvViewProj{ 1.0f };
        alignas(16) glm::vec3 m_Position{ 0.0f, 0.0f, 0.0f };
        alignas(4)  float     m_Pad{ 0.0f };
    };

    /** Scene-level data: camera + light count. Uploaded by AppRenderer::PushSceneUniforms.
     *  `m_LightIndex` selects the active light for the shadow pass (ignored by lit scene). */
    struct NOVA_API SceneUniforms {
        CameraGPU m_Camera{};
        alignas(4) int m_LightCount{ 0 };
        alignas(4) int m_LightIndex{ 0 };
    };

    /**
     * GPU instance element for `StructuredBuffer<InstanceGPU> nova.instances` (std430).
     * Instanced shaders index it with SV_VulkanInstanceID, which includes the draw's
     * firstInstance: a draw covers elements [firstInstance, firstInstance + instanceCount).
     */
    struct NOVA_API InstanceGPU {
        alignas(16) glm::mat4 m_Model{ 1.0f };
        alignas(4)  uint32_t  m_MaterialIndex{ 0 }; // element of `nova.materials`
        alignas(4)  uint32_t  m_Pad0{ 0 };
        alignas(4)  uint32_t  m_Pad1{ 0 };
        alignas(4)  uint32_t  m_Pad2{ 0 };
    };
    static_assert(sizeof(InstanceGPU) == 80, "InstanceGPU must match the std430 stride of InstanceGPU in NovaUniforms.slang");

    /** GPU light element for `StructuredBuffer<LightGPU> nova.scene.lights` (std430). */
    struct NOVA_API LightGPU {
        alignas(4)  int       m_Type{ 0 };           // 0=Directional, 1=Point, 2=Spot
        alignas(4)  int       m_CastShadow{ 0 };
        alignas(4)  int       m_ShadowMapIndex{ -1 };
        alignas(4)  float     m_Intensity{ 1.0f };
        alignas(16) glm::vec3 m_Color{ 1.0f };
        alignas(4)  float     m_Range{ 10.0f };
        alignas(16) glm::vec3 m_Direction{ 0.0f, -1.0f, 0.0f };
        alignas(4)  float     m_InnerConeCos{ 0.0f };
        alignas(16) glm::vec3 m_Position{ 0.0f };
        alignas(4)  float     m_OuterConeCos{ 0.0f };
        alignas(4)  float     m_ShadowBiasConstant{ 0.5f };
        alignas(4)  float     m_ShadowBiasSlope{ 1.0f };
        alignas(4)  float     m_ShadowNormalBias{ 0.012f };
        alignas(4)  float     m_PadBias{ 0.0f };
        alignas(16) glm::mat4 m_LightViewProj{ 1.0f };
    };

    struct NOVA_API MaterialGPU {
        alignas(4)  float       m_Base{ 0.8f };
        alignas(16) glm::vec3   m_BaseColor{ 1.0f, 1.0f, 1.0f };
        alignas(4)  float       m_DiffuseRoughness{ 0.0f };
        alignas(4)  float       m_Metalness{ 0.0f };
        alignas(16) glm::vec3   m_MetalColor{ 1.0f, 1.0f, 1.0f };
        alignas(4)  float       m_Specular{ 1.0f };
        alignas(16) glm::vec3   m_SpecularColor{ 1.0f, 1.0f, 1.0f };
        alignas(4)  float       m_SpecularRoughness{ 0.2f };
        alignas(4)  float       m_SpecularIOR{ 1.5f };
        alignas(4)  float       m_SpecularAnisotropy{ 0.0f };
        alignas(4)  float       m_SpecularRotation{ 0.0f };
        alignas(4)  float       m_Transmission{ 0.0f };
        alignas(16) glm::vec3   m_TransmissionColor{ 1.0f, 1.0f, 1.0f };
        alignas(4)  float       m_Subsurface{ 0.0f };
        alignas(16) glm::vec3   m_SubsurfaceColor{ 1.0f, 1.0f, 1.0f };
        alignas(16) glm::vec3   m_SubsurfaceRadius{ 1.0f, 1.0f, 1.0f };
        alignas(4)  float       m_SubsurfaceScale{ 1.0f };
        alignas(4)  float       m_SubsurfaceAnisotropy{ 0.0f };
        alignas(4)  float       m_Sheen{ 0.0f };
        alignas(16) glm::vec3   m_SheenColor{ 1.0f, 1.0f, 1.0f };
        alignas(4)  float       m_SheenRoughness{ 0.3f };
        alignas(4)  float       m_Coat{ 0.0f };
        alignas(16) glm::vec3   m_CoatColor{ 1.0f, 1.0f, 1.0f };
        alignas(4)  float       m_CoatRoughness{ 0.1f };
        alignas(4)  float       m_CoatAnisotropy{ 0.0f };
        alignas(4)  float       m_CoatRotation{ 0.0f };
        alignas(4)  float       m_CoatIOR{ 1.5f };
        alignas(4)  float       m_CoatAffectColor{ 0.0f };
        alignas(4)  float       m_CoatAffectRoughness{ 0.0f };
        alignas(4)  float       m_Emission{ 0.0f };
        alignas(16) glm::vec3   m_EmissionColor{ 1.0f, 1.0f, 1.0f };
        alignas(16) glm::vec3   m_Opacity{ 1.0f, 1.0f, 1.0f };
        alignas(4)  int         m_ThinWalled{ 0 };
        alignas(4)  int         m_IsOpaque{ 1 };
        alignas(8)  glm::uvec2  m_PadCbufferAlign{ 0u, 0u };
    };

    /**
     * GPU handles for `SceneParameterBlock` (`nova.scene.*`): scene UBO + lights SSBO.
     * Uploaded by the app (`PushSceneUniforms` / `UploadLights`), not rewritten per draw.
     */
    struct NOVA_API RHI_SceneParameterBlock {
        RHI_GpuBufferHandle m_Uniforms; // ConstantBuffer<SceneUniforms> scene.uniforms;
        RHI_GpuBufferHandle m_Lights;   // StructuredBuffer<LightGPU> scene.lights;

        bool IsValid() const {
            return m_Uniforms.IsValid() && m_Lights.IsValid();
        }
    };

    /**
     * C++ mirror of `ParameterBlock<NovaEngine> nova;` (NovaUniforms.slang): one GPU buffer handle
     * per buffer field of `NovaEngine`. `FrameUniforms` is a push constant (not a descriptor
     * buffer). Shadow map texture/sampler are render-graph resources bound by reflection name
     * after texture creation.
     * `m_Scene.m_Uniforms` holds a single value (one region per frame-in-flight).
     * `m_Material` is a legacy per-draw ConstantBuffer ring (MAX_MODEL_DRAWS) — prefer
     * `m_Materials` SSBO. `m_Scene.m_Lights` is a StructuredBuffer of up to MAX_LIGHTS elements.
     * `m_Instances` / `m_Materials` are per-frame StructuredBuffers read by instanced shaders
     * (one InstanceGPU per instance, materials referenced by index); the app uploads them once
     * per frame and grows them with EnsureGpuBufferCapacity.
     */
    struct NOVA_API RHI_EngineParameterBlock {
        RHI_SceneParameterBlock m_Scene;
        RHI_GpuBufferHandle     m_Material;  // ConstantBuffer<MaterialGPU> material (legacy);
        RHI_GpuBufferHandle     m_Instances; // StructuredBuffer<InstanceGPU> instances;
        RHI_GpuBufferHandle     m_Materials; // StructuredBuffer<MaterialGPU> materials;

        bool IsValid() const {
            return m_Scene.IsValid() && m_Material.IsValid()
                && m_Instances.IsValid() && m_Materials.IsValid();
        }
    };

    // name -> byte offset maps describing how SetParameter() values are packed into the engine
    // CPU mirror structs above. Padding fields are intentionally absent: they are never set.
    inline const std::unordered_map<std::string, size_t>& GetMaterialLayout() {
        static const std::unordered_map<std::string, size_t> kLayout = {
            { "m_Base",                 offsetof(MaterialGPU, m_Base) },
            { "m_BaseColor",            offsetof(MaterialGPU, m_BaseColor) },
            { "m_DiffuseRoughness",     offsetof(MaterialGPU, m_DiffuseRoughness) },
            { "m_Metalness",            offsetof(MaterialGPU, m_Metalness) },
            { "m_MetalColor",           offsetof(MaterialGPU, m_MetalColor) },
            { "m_Specular",             offsetof(MaterialGPU, m_Specular) },
            { "m_SpecularColor",        offsetof(MaterialGPU, m_SpecularColor) },
            { "m_SpecularRoughness",    offsetof(MaterialGPU, m_SpecularRoughness) },
            { "m_SpecularIOR",          offsetof(MaterialGPU, m_SpecularIOR) },
            { "m_SpecularAnisotropy",   offsetof(MaterialGPU, m_SpecularAnisotropy) },
            { "m_SpecularRotation",     offsetof(MaterialGPU, m_SpecularRotation) },
            { "m_Transmission",         offsetof(MaterialGPU, m_Transmission) },
            { "m_TransmissionColor",    offsetof(MaterialGPU, m_TransmissionColor) },
            { "m_Subsurface",           offsetof(MaterialGPU, m_Subsurface) },
            { "m_SubsurfaceColor",      offsetof(MaterialGPU, m_SubsurfaceColor) },
            { "m_SubsurfaceRadius",     offsetof(MaterialGPU, m_SubsurfaceRadius) },
            { "m_SubsurfaceScale",      offsetof(MaterialGPU, m_SubsurfaceScale) },
            { "m_SubsurfaceAnisotropy", offsetof(MaterialGPU, m_SubsurfaceAnisotropy) },
            { "m_Sheen",                offsetof(MaterialGPU, m_Sheen) },
            { "m_SheenColor",           offsetof(MaterialGPU, m_SheenColor) },
            { "m_SheenRoughness",       offsetof(MaterialGPU, m_SheenRoughness) },
            { "m_Coat",                 offsetof(MaterialGPU, m_Coat) },
            { "m_CoatColor",            offsetof(MaterialGPU, m_CoatColor) },
            { "m_CoatRoughness",        offsetof(MaterialGPU, m_CoatRoughness) },
            { "m_CoatAnisotropy",       offsetof(MaterialGPU, m_CoatAnisotropy) },
            { "m_CoatRotation",         offsetof(MaterialGPU, m_CoatRotation) },
            { "m_CoatIOR",              offsetof(MaterialGPU, m_CoatIOR) },
            { "m_CoatAffectColor",      offsetof(MaterialGPU, m_CoatAffectColor) },
            { "m_CoatAffectRoughness",  offsetof(MaterialGPU, m_CoatAffectRoughness) },
            { "m_Emission",             offsetof(MaterialGPU, m_Emission) },
            { "m_EmissionColor",        offsetof(MaterialGPU, m_EmissionColor) },
            { "m_Opacity",              offsetof(MaterialGPU, m_Opacity) },
            { "m_ThinWalled",           offsetof(MaterialGPU, m_ThinWalled) },
            { "m_IsOpaque",             offsetof(MaterialGPU, m_IsOpaque) },
        };
        return kLayout;
    }

    inline const std::unordered_map<std::string, size_t>& GetFrameLayout() {
        static const std::unordered_map<std::string, size_t> kLayout = {
            { "m_Resolution", offsetof(FrameUniforms, m_Resolution) },
            { "m_Time",       offsetof(FrameUniforms, m_Time) },
            { "m_TimeDelta",  offsetof(FrameUniforms, m_TimeDelta) },
            { "m_FrameRate",  offsetof(FrameUniforms, m_FrameRate) },
            { "m_Frame",      offsetof(FrameUniforms, m_Frame) },
            { "m_Mouse",      offsetof(FrameUniforms, m_Mouse) },
            { "m_Date",       offsetof(FrameUniforms, m_Date) },
        };
        return kLayout;
    }

} // namespace Nova::Core::Renderer::RHI

#endif // RHI_SHADERUNIFORMS_H