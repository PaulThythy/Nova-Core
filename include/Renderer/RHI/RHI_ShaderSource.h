#ifndef RHI_SHADERSOURCE_H
#define RHI_SHADERSOURCE_H

#include <filesystem>
#include <string>

#include "Api.h"
#include "Core/Buffer.h"
#include "Renderer/RHI/RHI_ShaderCompiler.h"

namespace Nova::Core::Renderer::RHI {

    /**
     * One compilable shader stage, as seen by the render graph and backends.
     * Implemented by Asset::Assets::ShaderAsset; keeps the RHI free of any Asset dependency.
     */
    class NOVA_API IShaderSource {
    public:
        virtual ~IShaderSource() = default;

        /** Compile if needed (cached). */
        virtual bool Compile() = 0;
        /** Force recompilation (hot reload). */
        virtual bool Recompile() = 0;

        virtual const Buffer& GetBinary() const = 0;
        virtual RHI_ShaderBinaryFormat GetBinaryFormat() const = 0;
        virtual const std::string& GetSource() const = 0;
        virtual const RHI_ProgramReflection& GetReflection() const = 0;
        virtual RHI_ShaderStage GetStage() const = 0;
        virtual const std::string& GetLastLog() const = 0;

        /** Source file watched for hot reload; empty when not file-backed. */
        virtual std::filesystem::path GetSourceFilePath() const = 0;
    };

} // namespace Nova::Core::Renderer::RHI

#endif // RHI_SHADERSOURCE_H