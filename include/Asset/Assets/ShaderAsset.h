#ifndef SHADERASSET_H
#define SHADERASSET_H

#include <filesystem>

#include "Api.h"
#include "Asset/Asset.h"
#include "Core/Buffer.h"
#include "Renderer/RHI/RHI_ShaderCompiler.h"
#include "Renderer/RHI/RHI_ShaderSource.h"

namespace Nova::Core::Asset::Assets {

    /**
     * Shader stage loaded from a .slang file. Compiles for `compileInput.m_TargetApi`
     * (Vulkan by default). Include directories: the `Shaders/` folder of every mounted root.
     */
    class NOVA_API ShaderAsset final : public Asset, public Renderer::RHI::IShaderSource {
    public:
        ShaderAsset(std::filesystem::path shaderPath,
            Nova::Core::Renderer::RHI::RHI_ShaderCompileInput compileInput = {});

        /** True for shader source formats (AssetFileFormat::Slang). */
        static bool IsSupportedFileExtension(const std::filesystem::path& path) {
            return Asset::IsSupportedFileExtension(path, AssetType::Shader);
        }

        bool Load() override { return Compile(); }
        bool Reload() override { return Recompile(); }
        bool IsLoaded() const override { return m_CompiledVulkan; }

        bool Compile() override;
        /** Force recompilation, useful for hot reload workflows. */
        bool Recompile() override;

        /**
         * Binary form stored in asset packs: compiled SPIR-V + reflection. Requires IsLoaded().
         * When the active asset pack contains this shader, Compile() loads it instead of running Slang.
         */
        bool Cook(Nova::Core::Buffer& outData) const;

        // Accessors populated after compilation.
        const Nova::Core::Buffer& GetBinary() const override;
        Nova::Core::Renderer::RHI::RHI_ShaderBinaryFormat GetBinaryFormat() const override;
        // Source .slang conservé après compilation (débogage).
        const std::string& GetSource() const override;
        const std::string& GetLastLog() const override { return m_LastLog; }
        const Nova::Core::Renderer::RHI::RHI_ProgramReflection& GetReflection() const override;
        Nova::Core::Renderer::RHI::RHI_ShaderStage GetStage() const override { return m_Input.m_Stage; }
        std::filesystem::path GetSourceFilePath() const override { return GetResolvedPath(); }

        const Nova::Core::Buffer& GetBinary(Nova::Core::GraphicsAPI api) const;
        Nova::Core::Renderer::RHI::RHI_ShaderBinaryFormat GetBinaryFormat(Nova::Core::GraphicsAPI api) const;
        const std::string& GetSource(Nova::Core::GraphicsAPI api) const;
        const Nova::Core::Renderer::RHI::RHI_ProgramReflection& GetReflection(Nova::Core::GraphicsAPI api) const;

    private:
        bool CompileInternal(Nova::Core::GraphicsAPI api, bool force);
        bool LoadCooked(const Nova::Core::Buffer& data);

        Nova::Core::Renderer::RHI::RHI_ShaderCompileInput m_Input;

        bool m_CompiledVulkan = false;

        Nova::Core::Renderer::RHI::RHI_ShaderBinaryFormat m_FormatVulkan =
            Nova::Core::Renderer::RHI::RHI_ShaderBinaryFormat::Unknown;
        Nova::Core::Buffer m_BinaryVulkan;

        std::string m_SourceVulkan;

        Nova::Core::Renderer::RHI::RHI_ProgramReflection m_ReflectionVulkan{};

        Nova::Core::GraphicsAPI m_LastCompiledApi = Nova::Core::GraphicsAPI::Vulkan;
        std::string m_LastLog;
    };

} // Nova::Core::Asset::Assets

#endif // SHADERASSET_H