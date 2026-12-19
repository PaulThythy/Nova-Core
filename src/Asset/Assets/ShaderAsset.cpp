#include "Asset/Assets/ShaderAsset.h"

#include <cstring>
#include <sstream>

#include "Asset/AssetPack.h"
#include "Core/FileSystem.h"
#include "Core/Log.h"
#include "Renderer/RHI/RHI_ShaderCache.h"

namespace Nova::Core::Asset::Assets {

    using namespace Nova::Core;
    using namespace Nova::Core::Renderer;

    namespace {
        constexpr uint32_t kCookedShaderMagic = 0x4853564E; // 'NVSH'
        constexpr uint32_t kCookedShaderVersion = 1;

        template <typename T>
        void WritePod(std::ostream& os, const T& value) {
            os.write(reinterpret_cast<const char*>(&value), sizeof(T));
        }

        template <typename T>
        bool ReadPod(std::istream& is, T& value) {
            return static_cast<bool>(is.read(reinterpret_cast<char*>(&value), sizeof(T)));
        }
    }

    ShaderAsset::ShaderAsset(std::filesystem::path shaderPath, RHI::RHI_ShaderCompileInput compileInput)
        : Asset(AssetType::Shader, std::move(shaderPath)),
        m_Input(std::move(compileInput))
    {
        m_Input.m_File = GetResolvedPath();

        if (m_Input.m_Stage == RHI::RHI_ShaderStage::Unknown) {
            m_Input.m_Stage = RHI::ShaderStageFromFileExtension(m_Path);
        }
    }

    const Buffer& ShaderAsset::GetBinary() const {
        return GetBinary(m_LastCompiledApi);
    }

    RHI::RHI_ShaderBinaryFormat ShaderAsset::GetBinaryFormat() const {
        return GetBinaryFormat(m_LastCompiledApi);
    }

    const std::string& ShaderAsset::GetSource() const {
        return GetSource(m_LastCompiledApi);
    }

    const RHI::RHI_ProgramReflection& ShaderAsset::GetReflection() const {
        return GetReflection(m_LastCompiledApi);
    }

    const Buffer& ShaderAsset::GetBinary(GraphicsAPI api) const {
        (void)api;
        return m_BinaryVulkan;
    }

    RHI::RHI_ShaderBinaryFormat ShaderAsset::GetBinaryFormat(GraphicsAPI api) const {
        (void)api;
        return m_FormatVulkan;
    }

    const std::string& ShaderAsset::GetSource(GraphicsAPI api) const {
        (void)api;
        return m_SourceVulkan;
    }

    const RHI::RHI_ProgramReflection& ShaderAsset::GetReflection(GraphicsAPI api) const {
        (void)api;
        return m_ReflectionVulkan;
    }

    bool ShaderAsset::Compile() {
        return CompileInternal(m_Input.m_TargetApi, false);
    }

    bool ShaderAsset::Recompile() {
        return CompileInternal(m_Input.m_TargetApi, true);
    }

    bool ShaderAsset::Cook(Buffer& outData) const {
        if (!m_CompiledVulkan || m_FormatVulkan != RHI::RHI_ShaderBinaryFormat::Spirv)
            return false;

        std::ostringstream os(std::ios::binary);
        WritePod(os, kCookedShaderMagic);
        WritePod(os, kCookedShaderVersion);
        WritePod(os, static_cast<uint32_t>(m_Input.m_Stage));
        WritePod(os, static_cast<uint32_t>(m_FormatVulkan));
        WritePod(os, m_BinaryVulkan.Size);
        os.write(reinterpret_cast<const char*>(m_BinaryVulkan.Data), static_cast<std::streamsize>(m_BinaryVulkan.Size));
        RHI::RHI_ShaderCache::WriteReflection(os, m_ReflectionVulkan);

        const std::string bytes = os.str();
        outData.Allocate(bytes.size());
        std::memcpy(outData.Data, bytes.data(), bytes.size());
        return true;
    }

    bool ShaderAsset::LoadCooked(const Buffer& data) {
        std::istringstream is(std::string(reinterpret_cast<const char*>(data.Data), static_cast<size_t>(data.Size)),
            std::ios::binary);

        uint32_t magic = 0, version = 0, stage = 0, format = 0;
        uint64_t binarySize = 0;
        if (!ReadPod(is, magic) || magic != kCookedShaderMagic || !ReadPod(is, version) || version != kCookedShaderVersion ||
            !ReadPod(is, stage) || !ReadPod(is, format) || !ReadPod(is, binarySize) || binarySize > data.Size) {
            m_LastLog = "Cooked shader has an incompatible format: " + m_Path.generic_string();
            return false;
        }

        Buffer binary(binarySize);
        RHI::RHI_ProgramReflection reflection{};
        if (!is.read(reinterpret_cast<char*>(binary.Data), static_cast<std::streamsize>(binarySize)) ||
            !RHI::RHI_ShaderCache::ReadReflection(is, reflection)) {
            m_LastLog = "Cooked shader is truncated: " + m_Path.generic_string();
            return false;
        }

        m_Input.m_Stage = static_cast<RHI::RHI_ShaderStage>(stage);
        m_FormatVulkan = static_cast<RHI::RHI_ShaderBinaryFormat>(format);
        m_BinaryVulkan = std::move(binary);
        m_ReflectionVulkan = std::move(reflection);
        m_SourceVulkan.clear();
        m_CompiledVulkan = true;
        m_LastCompiledApi = GraphicsAPI::Vulkan;
        m_LastLog.clear();
        return true;
    }

    bool ShaderAsset::CompileInternal(GraphicsAPI api, bool force) {
        if (api != GraphicsAPI::Vulkan) {
            m_LastLog = "ShaderAsset::CompileInternal: la compilation de shaders n'est supportée que pour Vulkan (OpenGL retiré).";
            m_LastCompiledApi = api;
            return false;
        }
        if (api == GraphicsAPI::Vulkan && m_CompiledVulkan && !force) {
            m_LastCompiledApi = api;
            return true;
        }

        // Shipped games carry precompiled shaders: no Slang compilation (nor shader sources) needed.
        if (auto pack = AssetPack::GetActive(); pack && pack->Contains(m_Path)) {
            Buffer cooked;
            std::string error;
            if (!pack->Read(m_Path, cooked, error)) {
                m_LastLog = std::move(error);
                m_CompiledVulkan = false;
                return false;
            }
            return LoadCooked(cooked);
        }

        RHI::RHI_ShaderCompileInput opts = m_Input;
        opts.m_TargetApi = api;

        for (const auto& [name, root] : FileSystem::GetMounts()) {
            const std::filesystem::path shaderRoot = root / "Shaders";
            if (FileSystem::Exists(shaderRoot))
                opts.m_IncludeDirs.push_back(shaderRoot);
        }

        opts.m_File = GetResolvedPath();
        opts.m_SkipCache = force;

        if (api == GraphicsAPI::Vulkan) {
            opts.m_Defines.emplace_back("NOVA_VULKAN", "1");
        }

        RHI::RHI_ShaderCompileResult out = RHI::RHI_ShaderCompiler::Compile(opts);

        m_LastLog = out.m_Log;
        if (!out.m_Success) {
            if (api == GraphicsAPI::Vulkan) m_CompiledVulkan = false;
            return false;
        }

        m_FormatVulkan = out.m_Format;
        m_BinaryVulkan = std::move(out.m_Binary);
        m_SourceVulkan = std::move(out.m_Source);
        m_ReflectionVulkan = std::move(out.m_Reflection);
        m_CompiledVulkan = true;

        m_Input.m_Stage = out.m_Stage;
        m_LastCompiledApi = api;
        return true;
    }


} // namespace Nova::Core::Asset::Assets