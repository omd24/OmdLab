#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Renderer
{
    // Compiled shader bytecode, backend-agnostic (DXIL via DXC on DX12, offline-compiled SPIR-V
    // on Vulkan). Its own header so both the front layer (Shader.h) and each backend's
    // implementation can see the full definition without including each other.
    struct CompiledShader
    {
        std::vector<uint8_t> bytecode;
        // Entry point the bytecode was compiled from. Vulkan names it again at pipeline creation
        // (SPIR-V modules keep their entry point names); DX12 doesn't need it.
        std::string entryPoint;
    };
}
