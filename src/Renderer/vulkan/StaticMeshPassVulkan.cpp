#include "StaticMeshPassVulkan.h"

#include "NotImplementedVulkan.h"

namespace Renderer
{
    void StaticMeshPassVulkan::Init() {}
    void StaticMeshPassVulkan::Shutdown() {}
    void StaticMeshPassVulkan::SetDrawItems(const std::vector<StaticMeshDrawItem>&) {}

    void StaticMeshPassVulkan::RenderOpaque(const StaticMeshRenderDesc&)
    {
        OMD_VK_NOT_IMPLEMENTED("StaticMeshPass");
    }

    void StaticMeshPassVulkan::RenderTransparent(const StaticMeshRenderDesc&) {}
}
