#include "ShaderVulkan.h"

#include "Foundation/Log.h"

#include <filesystem>
#include <fstream>
#include <string>

namespace Renderer
{
    CompiledShader ShaderVulkan::CompileShader(const char* path, const char* entryPoint, const char* target)
    {
        const std::filesystem::path source(path);
        const std::filesystem::path spirvPath =
            source.parent_path() / "spv" / (source.stem().string() + "_" + entryPoint + ".spv");

        CompiledShader shader;
        shader.entryPoint = entryPoint;
        std::ifstream file(spirvPath, std::ios::binary | std::ios::ate);
        if (!file)
        {
            Foundation::Log::Write(
                Foundation::Log::Severity::Error, "Renderer", "SPIR-V not found: %s (run build/compile-shaders-spirv.ps1)",
                spirvPath.string().c_str());
            return shader;
        }

        const std::streamsize size = file.tellg();
        file.seekg(0);
        shader.bytecode.resize(static_cast<size_t>(size));
        file.read(reinterpret_cast<char*>(shader.bytecode.data()), size);

        if (size <= 0 || size % 4 != 0)
        {
            Foundation::Log::Write(Foundation::Log::Severity::Error, "Renderer", "Invalid SPIR-V size %lld: %s", static_cast<long long>(size),
                spirvPath.string().c_str());
            shader.bytecode.clear();
            return shader;
        }

        Foundation::Log::Write(
            Foundation::Log::Severity::Info, "Renderer", "Loaded SPIR-V: %s [%s, %s], %lld bytes", spirvPath.string().c_str(), entryPoint, target,
            static_cast<long long>(size));
        return shader;
    }
}
