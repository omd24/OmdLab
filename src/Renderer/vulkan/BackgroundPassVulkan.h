#pragma once

#include "Renderer/BackgroundRenderDesc.h"

namespace Renderer
{
    // Stub (dev-only compute pass, off by default).
    struct BackgroundPassVulkan
    {
        static void Init();
        static void Shutdown();
        static void Render(const BackgroundRenderDesc& desc);
    };
}
