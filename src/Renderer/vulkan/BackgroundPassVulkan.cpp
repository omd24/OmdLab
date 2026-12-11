#include "BackgroundPassVulkan.h"

#include "NotImplementedVulkan.h"

namespace Renderer
{
    void BackgroundPassVulkan::Init() {}
    void BackgroundPassVulkan::Shutdown() {}

    void BackgroundPassVulkan::Render(const BackgroundRenderDesc&)
    {
        OMD_VK_NOT_IMPLEMENTED("BackgroundPass::Render");
    }
}
