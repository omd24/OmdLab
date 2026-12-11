#pragma once

#include "Foundation/Log.h"

// Temporary while the Vulkan backend is brought up pass by pass (see local/PORT_VULKAN_ANDROID.md):
// a backend entry point that has no Vulkan implementation yet logs this once per call site and
// does nothing, so the game runs and the gap is visible in the log rather than silent.
#define OMD_VK_NOT_IMPLEMENTED(what)                                                                                                     \
    do                                                                                                                                   \
    {                                                                                                                                    \
        static bool omdVkWarned = false;                                                                                                 \
        if (!omdVkWarned)                                                                                                                \
        {                                                                                                                                \
            omdVkWarned = true;                                                                                                          \
            Foundation::Log::Write(Foundation::Log::Severity::Warning, "Renderer", "%s: not implemented on Vulkan yet (no-op)", what);   \
        }                                                                                                                                \
    } while (0)
