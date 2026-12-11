#include "DebugDrawPassVulkan.h"

#include "NotImplementedVulkan.h"

namespace Renderer
{
    void DebugDrawPassVulkan::Init() {}
    void DebugDrawPassVulkan::Shutdown() {}
    void DebugDrawPassVulkan::SetLines(const std::vector<DebugDrawLine>&) {}

    void DebugDrawPassVulkan::Render(const DebugDrawRenderDesc&)
    {
        OMD_VK_NOT_IMPLEMENTED("DebugDrawPass");
    }
}
