#pragma once

#include "Foundation/Window.h"

namespace Renderer
{
    // ImGui context + Win32 platform backend, but no renderer backend yet: the game's ImGui
    // calls (HUD, menus, debug windows) run and take input, their draw data is discarded.
    // Texture requests are acknowledged without creating GPU textures (a "null" renderer
    // backend). imgui_impl_vulkan is the M3 replacement.
    struct ImGuiHelperVulkan
    {
        static void Init(const Foundation::NativeWindow& window);
        static void Shutdown();
        static void NewFrame();
        static void Render();
    };
}
