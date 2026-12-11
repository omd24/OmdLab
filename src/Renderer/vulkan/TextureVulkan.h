#pragma once

#include "Renderer/TextureHandle.h"

namespace Renderer
{
    // Stub: hands out handles so asset loading works, but creates no GPU image yet (M3).
    struct TextureVulkan
    {
        static TextureHandle Create(const void* pixels, unsigned int width, unsigned int height);
        static void Shutdown();
    };
}
