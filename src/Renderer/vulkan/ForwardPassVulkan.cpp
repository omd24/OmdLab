#include "ForwardPassVulkan.h"

#include "BufferVulkan.h"
#include "DeviceVulkan.h"
#include "Foundation/Debug.h"
#include "Foundation/Log.h"
#include "PipelineVulkan.h"
#include "Renderer/Buffer.h"
#include "Renderer/Pipeline.h"
#include "Renderer/Shader.h"

#include <DirectXMath.h>
#include <cstddef>
#include <iterator>

// Same triangle, shader and resources as ForwardPassDX12 - the first pass ported, used to bring
// up the Vulkan backend end to end (SPIR-V, pipeline, uniform buffer, descriptors, draw).
namespace
{
    struct TriangleVertex
    {
        float position[3];
        float color[3];
    };

    Renderer::PipelineHandle g_pipelineHandle;
    Renderer::BufferHandle g_vertexBufferHandle;
    VkDeviceSize g_vertexStride = 0;
    uint32_t g_vertexCount = 0;

    Renderer::BufferHandle g_cameraBufferHandle;
}

namespace Renderer
{
    void ForwardPassVulkan::Init()
    {
        CompiledShader vertexShader = Shader::CompileShader("data/shaders/Triangle.hlsl", "VSMain", "vs_6_0");
        OMD_ASSERT(!vertexShader.bytecode.empty(), "Forward pass vertex shader missing");
        CompiledShader pixelShader = Shader::CompileShader("data/shaders/Triangle.hlsl", "PSMain", "ps_6_0");
        OMD_ASSERT(!pixelShader.bytecode.empty(), "Forward pass pixel shader missing");

        const VertexAttribute vertexAttributes[] = {
            { "POSITION", 0, 3, offsetof(TriangleVertex, position) },
            { "COLOR", 0, 3, offsetof(TriangleVertex, color) },
        };

        GraphicsPipelineDesc pipelineDesc;
        pipelineDesc.vertexShader = &vertexShader;
        pipelineDesc.pixelShader = &pixelShader;
        pipelineDesc.vertexAttributes = vertexAttributes;
        pipelineDesc.vertexAttributeCount = static_cast<unsigned int>(std::size(vertexAttributes));
        pipelineDesc.constantBufferCount = 1;
        pipelineDesc.depthTestEnabled = true;
        g_pipelineHandle = Pipeline::CreateGraphics(pipelineDesc);

        const TriangleVertex vertices[] = {
            { { 0.0f, 0.5f, 0.0f }, { 1.0f, 0.0f, 0.0f } },
            { { 0.45f, -0.5f, 0.0f }, { 0.0f, 1.0f, 0.0f } },
            { { -0.45f, -0.5f, 0.0f }, { 0.0f, 0.0f, 1.0f } },
        };
        g_vertexBufferHandle = Buffer::Create(vertices, sizeof(vertices));
        g_vertexStride = sizeof(TriangleVertex);
        g_vertexCount = static_cast<uint32_t>(std::size(vertices));

        DirectX::XMFLOAT4X4 identity;
        DirectX::XMStoreFloat4x4(&identity, DirectX::XMMatrixIdentity());
        g_cameraBufferHandle = Buffer::Create(&identity, sizeof(identity));

        Foundation::Log::Write(Foundation::Log::Severity::Info, "Renderer", "Forward pass initialized");
    }

    void ForwardPassVulkan::Shutdown()
    {
    }

    void ForwardPassVulkan::Render(const ForwardRenderDesc& desc)
    {
        VkCommandBuffer cmd = DeviceVulkan::GetCommandBuffer();
        if (cmd == VK_NULL_HANDLE)
        {
            return; // no frame this time (see DeviceVulkan.h)
        }

        Buffer::Update(g_cameraBufferHandle, &desc.viewProjection, sizeof(desc.viewProjection));

        // Descriptor set: the Vulkan counterpart of SetGraphicsRootConstantBufferView(0, ...).
        VkDescriptorSet set = DeviceVulkan::AllocateFrameDescriptorSet(PipelineVulkan::GetSetLayout(g_pipelineHandle));
        VkDescriptorBufferInfo cameraInfo = { BufferVulkan::GetBuffer(g_cameraBufferHandle), 0, BufferVulkan::GetSize(g_cameraBufferHandle) };
        VkWriteDescriptorSet write = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        write.dstSet = set;
        write.dstBinding = 0;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        write.pBufferInfo = &cameraInfo;
        vkUpdateDescriptorSets(DeviceVulkan::GetDevice(), 1, &write, 0, nullptr);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, PipelineVulkan::GetPipeline(g_pipelineHandle));
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, PipelineVulkan::GetLayout(g_pipelineHandle), 0, 1, &set, 0, nullptr);

        const VkBuffer vertexBuffer = BufferVulkan::GetBuffer(g_vertexBufferHandle);
        const VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers2(cmd, 0, 1, &vertexBuffer, &offset, nullptr, &g_vertexStride);
        vkCmdDraw(cmd, g_vertexCount, 1, 0, 0);
    }
}
