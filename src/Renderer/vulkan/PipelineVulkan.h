#pragma once

#include "Renderer/PipelineDesc.h"

#include <vulkan/vulkan.h>

namespace Renderer
{
    // Descriptor bindings in set 0, mirroring the DX12 root signature built from the same
    // GraphicsPipelineDesc. Must match the register shifts in build/compile-shaders-spirv.ps1:
    //   b#  -> uniform buffer, binding #             (constantBufferCount of them, from 0)
    //   t#  -> sampled image,  binding kSrvBindingBase + #
    //   s0  -> sampler,        binding kSamplerBinding (immutable linear/wrap, the DX12 static sampler)
    constexpr uint32_t kSrvBindingBase = 16;
    constexpr uint32_t kSamplerBinding = 24;

    // Vertex attributes map to shader input locations by array order (DXC numbers HLSL vertex
    // inputs in declaration order); semantic names are not used. The vertex stride is dynamic
    // state (core in 1.3), passed at draw time like DX12's vertex buffer view.
    struct PipelineVulkan
    {
        static PipelineHandle CreateGraphics(const GraphicsPipelineDesc& desc);
        static PipelineHandle CreateCompute(const ComputePipelineDesc& desc);
        static void Shutdown();

        static VkPipeline GetPipeline(PipelineHandle handle);
        static VkPipelineLayout GetLayout(PipelineHandle handle);
        static VkDescriptorSetLayout GetSetLayout(PipelineHandle handle);
    };
}
