#include "NovaUniforms.slang"

// Field order and types must match Scene.vert.slang VSOut (excluding SV_Position).
// v_MaterialIndex is unused here but declared so SPIR-V locations match.
struct PSIn {
    float3 v_Normal;
    float3 v_Pos;
    float4 v_Color;
    nointerpolation uint v_MaterialIndex;
};

[shader("fragment")]
float4 main(PSIn input) : SV_Target0 {
    return input.v_Color;
}
