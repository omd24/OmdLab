#pragma once

namespace Renderer
{
    // Empty on DX12 too (UIPassDX12 draws nothing yet).
    struct UIPassVulkan
    {
        static void Init();
        static void Shutdown();
        static void Render();
    };
}
