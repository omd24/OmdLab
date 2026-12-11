#include "SkinnedMeshPassVulkan.h"

#include "NotImplementedVulkan.h"

namespace Renderer
{
    void SkinnedMeshPassVulkan::Init() {}
    void SkinnedMeshPassVulkan::Shutdown() {}
    void SkinnedMeshPassVulkan::SetDrawItems(const std::vector<SkinnedMeshDrawItem>&) {}

    void SkinnedMeshPassVulkan::RenderOpaque(const SkinnedMeshRenderDesc&)
    {
        OMD_VK_NOT_IMPLEMENTED("SkinnedMeshPass");
    }

    void SkinnedMeshPassVulkan::RenderTransparent(const SkinnedMeshRenderDesc&) {}
    void SkinnedMeshPassVulkan::RenderShadows(const SkinnedMeshRenderDesc&) {}
}
