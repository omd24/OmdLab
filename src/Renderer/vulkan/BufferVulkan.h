#pragma once

#include "Renderer/BufferHandle.h"

#include <cstddef>
#include <vulkan/vulkan.h>

namespace Renderer
{
    // Same model as BufferDX12 (upload-heap buffers rewritten in place): host-visible, coherent,
    // persistently mapped. Safe because a frame's GPU work is complete before EndFrame returns.
    // Each buffer is usable as vertex, index and uniform buffer - the front layer doesn't say
    // which, exactly as on DX12.
    struct BufferVulkan
    {
        static BufferHandle Create(const void* data, size_t sizeBytes);
        static void Update(BufferHandle handle, const void* data, size_t sizeBytes);
        static void Shutdown();

        static VkBuffer GetBuffer(BufferHandle handle);
        static VkDeviceSize GetSize(BufferHandle handle);
    };
}
