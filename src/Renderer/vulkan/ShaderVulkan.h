#pragma once

#include "Renderer/CompiledShader.h"

namespace Renderer
{
    // Vulkan has no runtime HLSL compiler here (and Android has none at all): shaders are
    // compiled offline to SPIR-V by build/compile-shaders-spirv.ps1. CompileShader keeps the
    // DX12 signature and loads data/shaders/spv/<file stem>_<entryPoint>.spv instead; `target`
    // is only used in the log line.
    struct ShaderVulkan
    {
        static CompiledShader CompileShader(const char* path, const char* entryPoint, const char* target);
    };
}
