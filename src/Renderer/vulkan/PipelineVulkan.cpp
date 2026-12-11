#include "PipelineVulkan.h"

#include "DeviceVulkan.h"
#include "Foundation/Debug.h"
#include "Foundation/Log.h"

#include <vector>

namespace
{
    struct PipelineEntry
    {
        VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
        VkPipelineLayout layout = VK_NULL_HANDLE;
        VkPipeline pipeline = VK_NULL_HANDLE;
    };

    std::vector<PipelineEntry> g_pipelines;
    VkSampler g_linearWrapSampler = VK_NULL_HANDLE;

    VkFormat FormatForFloatCount(unsigned int floatCount)
    {
        switch (floatCount)
        {
            case 1: return VK_FORMAT_R32_SFLOAT;
            case 2: return VK_FORMAT_R32G32_SFLOAT;
            case 3: return VK_FORMAT_R32G32B32_SFLOAT;
            case 4: return VK_FORMAT_R32G32B32A32_SFLOAT;
            default: OMD_ASSERT(false, "Unsupported vertex attribute float count %u", floatCount); return VK_FORMAT_UNDEFINED;
        }
    }

    VkShaderModule CreateModule(VkDevice device, const Renderer::CompiledShader& shader)
    {
        OMD_ASSERT(!shader.bytecode.empty(), "Empty SPIR-V");
        VkShaderModuleCreateInfo createInfo = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
        createInfo.codeSize = shader.bytecode.size();
        createInfo.pCode = reinterpret_cast<const uint32_t*>(shader.bytecode.data());
        VkShaderModule module = VK_NULL_HANDLE;
        Renderer::CheckVk(vkCreateShaderModule(device, &createInfo, nullptr, &module), "vkCreateShaderModule");
        return module;
    }

    // Same filtering/addressing as the DX12 static sampler (MIN_MAG_MIP_LINEAR, WRAP).
    VkSampler GetLinearWrapSampler(VkDevice device)
    {
        if (g_linearWrapSampler == VK_NULL_HANDLE)
        {
            VkSamplerCreateInfo samplerInfo = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
            samplerInfo.magFilter = VK_FILTER_LINEAR;
            samplerInfo.minFilter = VK_FILTER_LINEAR;
            samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
            samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            samplerInfo.maxLod = VK_LOD_CLAMP_NONE;
            Renderer::CheckVk(vkCreateSampler(device, &samplerInfo, nullptr, &g_linearWrapSampler), "vkCreateSampler");
        }
        return g_linearWrapSampler;
    }
}

namespace Renderer
{
    PipelineHandle PipelineVulkan::CreateGraphics(const GraphicsPipelineDesc& desc)
    {
        VkDevice device = DeviceVulkan::GetDevice();
        PipelineEntry entry;

        // Set layout: the Vulkan side of the DX12 root signature.
        std::vector<VkDescriptorSetLayoutBinding> bindings;
        for (uint32_t i = 0; i < desc.constantBufferCount; ++i)
        {
            bindings.push_back({ i, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr });
        }
        VkSampler sampler = VK_NULL_HANDLE;
        if (desc.srvCount > 0)
        {
            for (uint32_t i = 0; i < desc.srvCount; ++i)
            {
                bindings.push_back({ kSrvBindingBase + i, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr });
            }
            sampler = GetLinearWrapSampler(device);
            bindings.push_back({ kSamplerBinding, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, &sampler });
        }
        VkDescriptorSetLayoutCreateInfo setLayoutInfo = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        setLayoutInfo.bindingCount = static_cast<uint32_t>(bindings.size());
        setLayoutInfo.pBindings = bindings.data();
        CheckVk(vkCreateDescriptorSetLayout(device, &setLayoutInfo, nullptr, &entry.setLayout), "vkCreateDescriptorSetLayout");

        VkPipelineLayoutCreateInfo layoutInfo = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        layoutInfo.setLayoutCount = 1;
        layoutInfo.pSetLayouts = &entry.setLayout;
        CheckVk(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &entry.layout), "vkCreatePipelineLayout");

        VkShaderModule vertexModule = CreateModule(device, *desc.vertexShader);
        VkShaderModule fragmentModule = CreateModule(device, *desc.pixelShader);
        // SPIR-V keeps the HLSL entry point names (VSMain, PSMain, PSShadowMain, ...), and Vulkan
        // needs them at pipeline creation; DXIL doesn't, hence CompiledShader::entryPoint.
        OMD_ASSERT(!desc.vertexShader->entryPoint.empty() && !desc.pixelShader->entryPoint.empty(), "Shader entry point missing");
        VkPipelineShaderStageCreateInfo stages[2] = {};
        stages[0] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vertexModule,
                      desc.vertexShader->entryPoint.c_str(), nullptr };
        stages[1] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fragmentModule,
                      desc.pixelShader->entryPoint.c_str(), nullptr };

        std::vector<VkVertexInputAttributeDescription> attributes(desc.vertexAttributeCount);
        for (uint32_t i = 0; i < desc.vertexAttributeCount; ++i)
        {
            attributes[i] = { i, 0, FormatForFloatCount(desc.vertexAttributes[i].floatCount), desc.vertexAttributes[i].offset };
        }
        const VkVertexInputBindingDescription vertexBinding = { 0, 0, VK_VERTEX_INPUT_RATE_VERTEX }; // stride is dynamic
        VkPipelineVertexInputStateCreateInfo vertexInput = { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        if (desc.vertexAttributeCount > 0)
        {
            vertexInput.vertexBindingDescriptionCount = 1;
            vertexInput.pVertexBindingDescriptions = &vertexBinding;
            vertexInput.vertexAttributeDescriptionCount = desc.vertexAttributeCount;
            vertexInput.pVertexAttributeDescriptions = attributes.data();
        }

        VkPipelineInputAssemblyStateCreateInfo inputAssembly = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
        inputAssembly.topology =
            desc.topology == GraphicsPipelineDesc::Topology::Line ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo viewportState = { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
        viewportState.viewportCount = 1;
        viewportState.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo rasterizer = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
        rasterizer.cullMode = desc.cullBackFaces ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
        // D3D's default front face is clockwise. The negative-height viewport (DeviceVulkan)
        // keeps D3D's screen orientation, so the same winding rule applies.
        rasterizer.frontFace = VK_FRONT_FACE_CLOCKWISE;
        rasterizer.lineWidth = 1.0f;

        VkPipelineMultisampleStateCreateInfo multisample = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
        multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineDepthStencilStateCreateInfo depthStencil = { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        depthStencil.depthTestEnable = desc.depthTestEnabled ? VK_TRUE : VK_FALSE;
        depthStencil.depthWriteEnable = (desc.depthTestEnabled && desc.depthWriteEnabled) ? VK_TRUE : VK_FALSE;
        depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
        depthStencil.stencilTestEnable = desc.stencilOncePerPixel ? VK_TRUE : VK_FALSE;
        if (desc.stencilOncePerPixel)
        {
            // Same as DX12: pass where stencil != reference, then write the reference.
            VkStencilOpState once = {};
            once.compareOp = VK_COMPARE_OP_NOT_EQUAL;
            once.passOp = VK_STENCIL_OP_REPLACE;
            once.failOp = VK_STENCIL_OP_KEEP;
            once.depthFailOp = VK_STENCIL_OP_KEEP;
            once.compareMask = 0xFF;
            once.writeMask = 0xFF;
            depthStencil.front = once;
            depthStencil.back = once;
        }

        VkPipelineColorBlendAttachmentState blend = {};
        blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        if (desc.alphaBlendEnabled)
        {
            blend.blendEnable = VK_TRUE;
            blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            blend.colorBlendOp = VK_BLEND_OP_ADD;
            blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
            blend.alphaBlendOp = VK_BLEND_OP_ADD;
        }
        if (desc.multiplyBlendEnabled)
        {
            blend.blendEnable = VK_TRUE;
            blend.srcColorBlendFactor = VK_BLEND_FACTOR_ZERO;
            blend.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_COLOR;
            blend.colorBlendOp = VK_BLEND_OP_ADD;
            blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
            blend.alphaBlendOp = VK_BLEND_OP_ADD;
        }
        VkPipelineColorBlendStateCreateInfo colorBlend = { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        colorBlend.attachmentCount = 1;
        colorBlend.pAttachments = &blend;

        std::vector<VkDynamicState> dynamicStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        if (desc.vertexAttributeCount > 0)
        {
            dynamicStates.push_back(VK_DYNAMIC_STATE_VERTEX_INPUT_BINDING_STRIDE);
        }
        if (desc.stencilOncePerPixel)
        {
            dynamicStates.push_back(VK_DYNAMIC_STATE_STENCIL_REFERENCE);
        }
        VkPipelineDynamicStateCreateInfo dynamicState = { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
        dynamicState.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
        dynamicState.pDynamicStates = dynamicStates.data();

        // The depth/stencil attachment is always bound during rendering (DeviceVulkan), so the
        // pipeline always declares its format; depthTestEnable decides whether it's used.
        const VkFormat colorFormat = DeviceVulkan::GetColorFormat();
        const VkFormat depthFormat = DeviceVulkan::GetDepthFormat();
        VkPipelineRenderingCreateInfo renderingInfo = { VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachmentFormats = &colorFormat;
        renderingInfo.depthAttachmentFormat = depthFormat;
        renderingInfo.stencilAttachmentFormat = depthFormat;

        VkGraphicsPipelineCreateInfo pipelineInfo = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        pipelineInfo.pNext = &renderingInfo;
        pipelineInfo.stageCount = 2;
        pipelineInfo.pStages = stages;
        pipelineInfo.pVertexInputState = &vertexInput;
        pipelineInfo.pInputAssemblyState = &inputAssembly;
        pipelineInfo.pViewportState = &viewportState;
        pipelineInfo.pRasterizationState = &rasterizer;
        pipelineInfo.pMultisampleState = &multisample;
        pipelineInfo.pDepthStencilState = &depthStencil;
        pipelineInfo.pColorBlendState = &colorBlend;
        pipelineInfo.pDynamicState = &dynamicState;
        pipelineInfo.layout = entry.layout;
        CheckVk(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &entry.pipeline), "vkCreateGraphicsPipelines");

        vkDestroyShaderModule(device, vertexModule, nullptr);
        vkDestroyShaderModule(device, fragmentModule, nullptr);

        g_pipelines.push_back(entry);
        PipelineHandle handle;
        handle.index = static_cast<int>(g_pipelines.size() - 1);
        Foundation::Log::Write(Foundation::Log::Severity::Info, "Renderer", "Graphics pipeline created (set layout + pipeline), handle %d", handle.index);
        return handle;
    }

    PipelineHandle PipelineVulkan::CreateCompute(const ComputePipelineDesc&)
    {
        // Only BackgroundPass uses compute, and it has no Vulkan implementation yet.
        Foundation::Log::Write(Foundation::Log::Severity::Warning, "Renderer", "Compute pipelines are not implemented on Vulkan yet");
        return PipelineHandle{};
    }

    void PipelineVulkan::Shutdown()
    {
        DeviceVulkan::WaitIdle();
        VkDevice device = DeviceVulkan::GetDevice();
        for (PipelineEntry& entry : g_pipelines)
        {
            vkDestroyPipeline(device, entry.pipeline, nullptr);
            vkDestroyPipelineLayout(device, entry.layout, nullptr);
            vkDestroyDescriptorSetLayout(device, entry.setLayout, nullptr);
        }
        g_pipelines.clear();
        if (g_linearWrapSampler != VK_NULL_HANDLE)
        {
            vkDestroySampler(device, g_linearWrapSampler, nullptr);
            g_linearWrapSampler = VK_NULL_HANDLE;
        }
    }

    VkPipeline PipelineVulkan::GetPipeline(PipelineHandle handle)
    {
        return g_pipelines[static_cast<size_t>(handle.index)].pipeline;
    }

    VkPipelineLayout PipelineVulkan::GetLayout(PipelineHandle handle)
    {
        return g_pipelines[static_cast<size_t>(handle.index)].layout;
    }

    VkDescriptorSetLayout PipelineVulkan::GetSetLayout(PipelineHandle handle)
    {
        return g_pipelines[static_cast<size_t>(handle.index)].setLayout;
    }
}
