#pragma once

#include "PlatformMacros.h"

#include "Foundation/Window.h"

#if defined(OMD_GFX_DX12)
    #include "dx12/DeviceDX12.h"
#elif defined(OMD_GFX_VULKAN)
    #include "vulkan/DeviceVulkan.h"
#endif

#include <vector>

namespace Renderer
{
    // Owns the graphics device, swap chain, and per-frame submission state.
    // Backend-agnostic front layer - see PlatformMacros.h.
    struct Device : public OMD_GFX_CLASS(Device)
    {
        static void Init(const Foundation::NativeWindow& window, unsigned int width, unsigned int height)
        {
            OMD_GFX_CALL(Device, Init(window, width, height));
        }

        static void Shutdown()
        {
            OMD_GFX_CALL(Device, Shutdown());
        }

        // One frame's fixed recipe - see RenderTasks for where these get
        // called in order, and DeviceDX12.h for what each stage does.
        static void BeginFrame()
        {
            OMD_GFX_CALL(Device, BeginFrame());
        }

        // Copies the compute target into the back buffer and binds the
        // back buffer as the active render target - use after a compute
        // pass has actually written the compute target this frame.
        static void CompositeComputeTarget()
        {
            OMD_GFX_CALL(Device, CompositeComputeTarget());
        }

        // Alternative to CompositeComputeTarget() for when no compute pass
        // ran this frame - clears the back buffer directly and binds it,
        // instead of copying in the compute target's frozen last content.
        static void ClearAndBindRenderTarget()
        {
            OMD_GFX_CALL(Device, ClearAndBindRenderTarget());
        }

        // Ends a frame: closes and submits the command list, presents, and
        // waits for the GPU to finish (fully synchronous - no multi-frame
        // pipelining).
        //
        // TODO(OM): pipeline multiple frames in flight once performance
        // actually demands it.
        // Whether Present waits for the display's refresh (default). Unattended runs turn this off so frames
        // are produced as fast as they can be rendered.
        static void SetVSync(bool enabled)
        {
            OMD_GFX_CALL(Device, SetVSync(enabled));
        }

        static void EndFrame()
        {
            OMD_GFX_CALL(Device, EndFrame());
        }

        // Current back buffer size - tracks live window resizes, not just
        // the size passed to Init(). For callers (e.g. a camera's aspect
        // ratio) that need to stay correct across a resize.
        static unsigned int GetWidth()
        {
            return OMD_GFX_CALL(Device, GetWidth());
        }

        static unsigned int GetHeight()
        {
            return OMD_GFX_CALL(Device, GetHeight());
        }

        // Dev capture of the rendered frame - see the backend header for the readback timing.
        // RequestCapture() before the frame's DoFrame(); TakeCapture() after it returns.
        static void RequestCapture()
        {
            OMD_GFX_CALL(Device, RequestCapture());
        }

        static bool TakeCapture(std::vector<unsigned char>& outRgba, unsigned& outWidth, unsigned& outHeight)
        {
            return OMD_GFX_CALL(Device, TakeCapture(outRgba, outWidth, outHeight));
        }
    };
}
