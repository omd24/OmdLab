#pragma once

#include "Foundation/Window.h"

#include <vector>
#include <vulkan/vulkan.h>

namespace Renderer
{
    // Vulkan counterpart of DeviceDX12: instance, physical/logical device, one graphics+present
    // queue, swap chain, depth buffer and the per-frame command buffer. Same frame model as DX12:
    // one frame in flight, EndFrame() waits for the GPU before returning, so per-frame resources
    // (descriptor pool, rewritten uniform buffers) are never in use by the GPU outside a frame.
    //
    // Requires Vulkan 1.3 (dynamic rendering, synchronization2, dynamic vertex binding stride).
    //
    // "No frame" rule: while the window has no drawable area (minimized, or later: Android
    // without a surface), BeginFrame() records nothing and GetCommandBuffer() returns
    // VK_NULL_HANDLE until the next BeginFrame(). Passes check for that and skip their draws.
    struct DeviceVulkan
    {
        static void Init(const Foundation::NativeWindow& window, unsigned int width, unsigned int height);
        static void Shutdown();

        // See DeviceDX12.h for the frame recipe. CompositeComputeTarget() falls back to a plain
        // clear while BackgroundPass has no Vulkan implementation.
        static void BeginFrame();
        static void CompositeComputeTarget();
        static void ClearAndBindRenderTarget();
        static void EndFrame();

        // FIFO (wait for the display) or the fastest available non-waiting present mode.
        static void SetVSync(bool enabled);

        static unsigned int GetWidth();
        static unsigned int GetHeight();

        // Dev capture: not implemented on Vulkan yet (RequestCapture logs once, TakeCapture
        // returns false).
        static void RequestCapture();
        static bool TakeCapture(std::vector<unsigned char>& outRgba, unsigned& outWidth, unsigned& outHeight);

        // For other vulkan/ backend files.
        static VkDevice GetDevice();
        static VkPhysicalDevice GetPhysicalDevice();
        static VkCommandBuffer GetCommandBuffer(); // VK_NULL_HANDLE when this frame draws nothing
        static VkFormat GetColorFormat();
        static VkFormat GetDepthFormat();
        static void WaitIdle();

        // Index of a memory type allowed by typeBits that has all of the requested properties.
        static uint32_t FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags properties);

        // Descriptor set from a pool reset at every BeginFrame(): valid for this frame only.
        static VkDescriptorSet AllocateFrameDescriptorSet(VkDescriptorSetLayout layout);
    };

    // Asserts on a failed VkResult with the call's name, like CheckHr in the dx12/ files.
    void CheckVk(VkResult result, const char* what);
}
