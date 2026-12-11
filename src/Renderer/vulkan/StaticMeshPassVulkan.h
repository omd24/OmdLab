#pragma once

#include "Renderer/StaticMeshDrawItem.h"
#include "Renderer/StaticMeshRenderDesc.h"

#include <vector>

namespace Renderer
{
    // Stub until M3.
    struct StaticMeshPassVulkan
    {
        static void Init();
        static void Shutdown();
        static void SetDrawItems(const std::vector<StaticMeshDrawItem>& items);
        static void RenderOpaque(const StaticMeshRenderDesc& desc);
        static void RenderTransparent(const StaticMeshRenderDesc& desc);
    };
}
