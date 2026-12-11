#pragma once

#include "Renderer/SkinnedMeshDrawItem.h"
#include "Renderer/SkinnedMeshRenderDesc.h"

#include <vector>

namespace Renderer
{
    // Stub until M3.
    struct SkinnedMeshPassVulkan
    {
        static void Init();
        static void Shutdown();
        static void SetDrawItems(const std::vector<SkinnedMeshDrawItem>& items);
        static void RenderOpaque(const SkinnedMeshRenderDesc& desc);
        static void RenderTransparent(const SkinnedMeshRenderDesc& desc);
        static void RenderShadows(const SkinnedMeshRenderDesc& desc);
    };
}
