#pragma once

#include "Foundation/Window.h"

namespace Renderer
{
    struct ImGuiHelperDX12
    {
        static void Init(const Foundation::NativeWindow& window);
        static void Shutdown();
        static void NewFrame();
        static void Render();
    };
}
