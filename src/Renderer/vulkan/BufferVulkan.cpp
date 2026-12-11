#include "BufferVulkan.h"

#include "DeviceVulkan.h"
#include "Foundation/Debug.h"
#include "Foundation/Log.h"

#include <cstring>
#include <vector>

namespace
{
    struct BufferEntry
    {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        void* mapped = nullptr;
        VkDeviceSize size = 0;
    };

    std::vector<BufferEntry> g_buffers;
}

namespace Renderer
{
    BufferHandle BufferVulkan::Create(const void* data, size_t sizeBytes)
    {
        VkDevice device = DeviceVulkan::GetDevice();

        BufferEntry entry;
        entry.size = sizeBytes;

        VkBufferCreateInfo bufferInfo = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bufferInfo.size = sizeBytes;
        bufferInfo.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
                           VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        CheckVk(vkCreateBuffer(device, &bufferInfo, nullptr, &entry.buffer), "vkCreateBuffer");

        VkMemoryRequirements requirements;
        vkGetBufferMemoryRequirements(device, entry.buffer, &requirements);
        VkMemoryAllocateInfo allocInfo = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        allocInfo.allocationSize = requirements.size;
        allocInfo.memoryTypeIndex =
            DeviceVulkan::FindMemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        // TODO(OM): one allocation per buffer is fine at this scene size; sub-allocate if the
        // count approaches maxMemoryAllocationCount (often 4096).
        CheckVk(vkAllocateMemory(device, &allocInfo, nullptr, &entry.memory), "vkAllocateMemory (buffer)");
        CheckVk(vkBindBufferMemory(device, entry.buffer, entry.memory, 0), "vkBindBufferMemory");
        CheckVk(vkMapMemory(device, entry.memory, 0, VK_WHOLE_SIZE, 0, &entry.mapped), "vkMapMemory");

        if (data != nullptr)
        {
            std::memcpy(entry.mapped, data, sizeBytes);
        }

        g_buffers.push_back(entry);
        BufferHandle handle;
        handle.index = static_cast<int>(g_buffers.size() - 1);
        Foundation::Log::Write(Foundation::Log::Severity::Info, "Renderer", "Buffer created: %zu bytes, handle %d", sizeBytes, handle.index);
        return handle;
    }

    void BufferVulkan::Update(BufferHandle handle, const void* data, size_t sizeBytes)
    {
        OMD_ASSERT(handle.index >= 0 && handle.index < static_cast<int>(g_buffers.size()), "Invalid buffer handle %d", handle.index);
        BufferEntry& entry = g_buffers[static_cast<size_t>(handle.index)];
        OMD_ASSERT(sizeBytes <= entry.size, "Buffer update of %zu bytes exceeds buffer size %llu", sizeBytes,
            static_cast<unsigned long long>(entry.size));
        std::memcpy(entry.mapped, data, sizeBytes);
    }

    void BufferVulkan::Shutdown()
    {
        DeviceVulkan::WaitIdle();
        VkDevice device = DeviceVulkan::GetDevice();
        for (BufferEntry& entry : g_buffers)
        {
            vkDestroyBuffer(device, entry.buffer, nullptr);
            vkFreeMemory(device, entry.memory, nullptr); // also unmaps
        }
        g_buffers.clear();
    }

    VkBuffer BufferVulkan::GetBuffer(BufferHandle handle)
    {
        return g_buffers[static_cast<size_t>(handle.index)].buffer;
    }

    VkDeviceSize BufferVulkan::GetSize(BufferHandle handle)
    {
        return g_buffers[static_cast<size_t>(handle.index)].size;
    }
}
