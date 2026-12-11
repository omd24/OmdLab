#pragma once

#include "Renderer/DebugDrawLine.h"
#include "Renderer/DebugDrawRenderDesc.h"

#include <vector>

namespace Renderer
{
    // Stub (dev-only collision lines, off by default).
    struct DebugDrawPassVulkan
    {
        static void Init();
        static void Shutdown();
        static void SetLines(const std::vector<DebugDrawLine>& lines);
        static void Render(const DebugDrawRenderDesc& desc);
    };
}
