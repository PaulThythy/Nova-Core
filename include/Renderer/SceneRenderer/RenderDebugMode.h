#ifndef RENDERDEBUGMODE_H
#define RENDERDEBUGMODE_H

namespace Nova::Core::Renderer {

    /** Shading used by SceneRenderer for the main scene pass. */
    enum class RenderDebugMode : int {
        Lit = 0,
        Unlit,
        Wireframe,
        Normals,
        Positions,
        VertexColor,
        Depth,
        Count
    };

    inline const char* ToString(RenderDebugMode mode) {
        switch (mode) {
            case RenderDebugMode::Lit:         return "Lit";
            case RenderDebugMode::Unlit:       return "Unlit";
            case RenderDebugMode::Wireframe:   return "Wireframe";
            case RenderDebugMode::Normals:     return "Normals";
            case RenderDebugMode::Positions:   return "Positions";
            case RenderDebugMode::VertexColor: return "Vertex Color";
            case RenderDebugMode::Depth:       return "Depth";
            default:                           return "Unknown";
        }
    }

} // namespace Nova::Core::Renderer

#endif // RENDERDEBUGMODE_H
