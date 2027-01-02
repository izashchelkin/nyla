static void
RhiSetFrameConstant(rhi_cmdlist Cmd, byteview Data)
{
    DASSERT(Data.Size <= RhiState->Limits.FrameConstantSize);

    memcpy(RhiMapBuffer(RhiState->ConstantsUniformBuffer) + Cmd->FrameConstantHead, Data.Data, Data.Size);
}

static void
RhiSetPassConstant(rhi_cmdlist Cmd, byteview Data)
{
    DASSERT(Data.Size <= RhiState->Limits.PassConstantSize);

    memcpy(RhiMapBuffer(RhiState->ConstantsUniformBuffer) + Cmd->PassConstantHead, Data.Data, Data.Size);
}

static void
RhiSetDrawConstant(rhi_cmdlist Cmd, byteview Data)
{
    DASSERT(Data.Size <= RhiState->Limits.DrawConstantSize);

    memcpy(RhiMapBuffer(RhiState->ConstantsUniformBuffer) + Cmd->DrawConstantHead, Data.Data, Data.Size);
}

static void
RhiCmdBindGraphicsPipeline(rhi_cmdlist Cmd, rhi_graphics_pipeline Pipeline)
{
    vkCmdBindPipeline(Cmd->Cmdbuf, VK_PIPELINE_BIND_POINT_GRAPHICS, Pipeline->Pipeline);
    Cmd->BoundGraphicsPipeline = Pipeline;

    VkDescriptorSet DescriptorSets[2];
    DescriptorSets[0] = RhiState->TexturesDescriptorTable.Set;
    DescriptorSets[1] = RhiState->SamplersDescriptorTable.Set;

    vkCmdBindDescriptorSets(Cmd->Cmdbuf, VK_PIPELINE_BIND_POINT_GRAPHICS, Pipeline->Layout, 1, COUNT(DescriptorSets),
                            DescriptorSets, 0, nullptr);
}

static void
RhiCmdBindVertexBuffers(alloc* Scratch, rhi_cmdlist Cmd, uint32_t FirstBinding, rhi_buffer* Buffers, uint32_t Count,
                        uint64_t* Offsets)
{
    uint8_t* ScratchMark = Scratch->At;

    VkBuffer* Handles = PUSH_ALLOC_UNINITIALIZED(Scratch, VkBuffer, Count);
    for (uint32_t i = 0; i < Count; ++i)
        Handles[i] = Buffers[i]->Buffer;

    vkCmdBindVertexBuffers(Cmd->Cmdbuf, FirstBinding, Count, Handles, Offsets);
    Scratch->At = ScratchMark;
}

static void
RhiCmdBindIndexBuffer(rhi_cmdlist Cmd, rhi_buffer Buffer, uint64_t Offset)
{
    vkCmdBindIndexBuffer(Cmd->Cmdbuf, Buffer->Buffer, Offset, VK_INDEX_TYPE_UINT32);
}

static void
CmdDrawInternal(rhi_cmdlist_data* Cmd)
{
    uint32_t Offsets[3];
    Offsets[0] = Cmd->FrameConstantHead;
    Offsets[1] = Cmd->PassConstantHead;
    Offsets[2] = Cmd->DrawConstantHead;

    vkCmdBindDescriptorSets(Cmd->Cmdbuf, VK_PIPELINE_BIND_POINT_GRAPHICS, Cmd->BoundGraphicsPipeline->Layout, 0, 1,
                            &RhiState->ConstantsDescriptorTable.Set, COUNT(Offsets), Offsets);

    Cmd->DrawConstantHead += CbvOffset(RhiState->Limits.DrawConstantSize);
}

static void
RhiCmdDraw(rhi_cmdlist Cmd, uint32_t VertexCount, uint32_t InstanceCount, uint32_t FirstVertex, uint32_t FirstInstance)
{
    CmdDrawInternal(Cmd);
    vkCmdDraw(Cmd->Cmdbuf, VertexCount, InstanceCount, FirstVertex, FirstInstance);
}

static void
RhiCmdDrawIndexed(rhi_cmdlist Cmd, uint32_t IndexCount, int32_t VertexOffset, uint32_t InstanceCount,
                  uint32_t FirstIndex, uint32_t FirstInstance)
{
    CmdDrawInternal(Cmd);
    vkCmdDrawIndexed(Cmd->Cmdbuf, IndexCount, InstanceCount, FirstIndex, VertexOffset, FirstInstance);
}

static rhi_graphics_pipeline
RhiCreateGraphicsPipeline(alloc* Scratch, const char* Name, rhi_shader VertexShader, rhi_shader PixelShader,
                          rhi_vertex_binding_desc* VertexBindings, uint64_t VertexBindingsCount,
                          rhi_vertex_attribute_desc* VertexAttributes, uint64_t VertexAttributesCount,
                          rhi_texture_format* ColorTargetFormats, uint64_t ColorTargetFormatsCount,
                          rhi_pipeline_flags Flags, rhi_texture_format DepthFormat)
{
    uint8_t* ScratchMark = Scratch->At;

    spv_shader* VertexSpv = PUSH_ALLOC(Scratch, spv_shader, 1);
    ProcessSpvShader(VertexSpv, VertexShader->Spv, VertexShader->SpvCount,
                     PUSH_ALLOC(Scratch, uint32_t, VertexShader->SpvCount));

    spv_shader* PixelSpv = PUSH_ALLOC(Scratch, spv_shader, 1);
    ProcessSpvShader(PixelSpv, PixelShader->Spv, PixelShader->SpvCount,
                     PUSH_ALLOC(Scratch, uint32_t, PixelShader->SpvCount));

    rhi_graphics_pipeline_data* Pipeline = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.GraphicsPipelinesCount; ++i) {
        if (!(RhiState->GraphicsPipelines[i].Flags & VulkanFlag_Used)) {
            Pipeline = &RhiState->GraphicsPipelines[i];
            Pipeline->Flags |= VulkanFlag_Used;
            break;
        }
    }

    DASSERT(Pipeline, "vulkan graphics pipeline pool exhausted");

    Pipeline->BindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;

    VkVertexInputBindingDescription* VkVertexBindings =
        PUSH_ALLOC(Scratch, VkVertexInputBindingDescription, VertexBindingsCount);

    for (uint32_t i = 0; i < VertexBindingsCount; ++i) {
        rhi_vertex_binding_desc* Binding = &VertexBindings[i];

        VkVertexBindings[i].binding = Binding->Binding;
        VkVertexBindings[i].stride = Binding->Stride;
        VkVertexBindings[i].inputRate = ConvertVulkanInputRate(Binding->InputRate);
    }

    VkVertexInputAttributeDescription* VkVertexAttributes =
        PUSH_ALLOC(Scratch, VkVertexInputAttributeDescription, VertexAttributesCount);

    for (uint32_t i = 0; i < VertexAttributesCount; ++i) {
        rhi_vertex_attribute_desc* Attribute = &VertexAttributes[i];

        VkVertexAttributes[i].location =
            FindLocationBySemantic(VertexSpv, Attribute->Semantic, SpvStorageClassInput);

        VkVertexAttributes[i].binding = Attribute->Binding;
        VkVertexAttributes[i].format = ConvertVertexFormatIntoVkFormat(Attribute->Format);
        VkVertexAttributes[i].offset = Attribute->Offset;
    }

    LinkSpvShaders(VertexSpv, PixelSpv);

    VkShaderModule VsModule;
    {
        VkShaderModuleCreateInfo CreateInfo{};
        CreateInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        CreateInfo.codeSize = VertexSpv->WordCount * sizeof(uint32_t);
        CreateInfo.pCode = VertexSpv->Words;

        VK_CHECK(vkCreateShaderModule(RhiState->Dev, &CreateInfo, RhiState->vkAlloc, &VsModule));
    }

    VkShaderModule PsModule;
    {
        VkShaderModuleCreateInfo CreateInfo{};
        CreateInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        CreateInfo.codeSize = PixelSpv->WordCount * sizeof(uint32_t);
        CreateInfo.pCode = PixelSpv->Words;

        VK_CHECK(vkCreateShaderModule(RhiState->Dev, &CreateInfo, RhiState->vkAlloc, &PsModule));
    }

    VkPipelineShaderStageCreateInfo* Stages = PUSH_ALLOC(Scratch, VkPipelineShaderStageCreateInfo, 2);

    Stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    Stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    Stages[0].module = VsModule;
    Stages[0].pName = "main";

    Stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    Stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    Stages[1].module = PsModule;
    Stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo VertexInputStateCreateInfo{};
    VertexInputStateCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VertexInputStateCreateInfo.vertexBindingDescriptionCount = VertexBindingsCount;
    VertexInputStateCreateInfo.pVertexBindingDescriptions = VkVertexBindings;
    VertexInputStateCreateInfo.vertexAttributeDescriptionCount = VertexAttributesCount;
    VertexInputStateCreateInfo.pVertexAttributeDescriptions = VkVertexAttributes;

    VkPipelineRasterizationStateCreateInfo RasterizerCreateInfo{};
    RasterizerCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    RasterizerCreateInfo.depthClampEnable = VK_FALSE;
    RasterizerCreateInfo.rasterizerDiscardEnable = VK_FALSE;
    RasterizerCreateInfo.polygonMode = VK_POLYGON_MODE_FILL;
    RasterizerCreateInfo.cullMode = ConvertVulkanCullMode(Flags);
    RasterizerCreateInfo.frontFace = ConvertVulkanFrontFace(Flags);
    RasterizerCreateInfo.lineWidth = 1.0f;

    VkPipelineInputAssemblyStateCreateInfo InputAssemblyCreateInfo{};
    InputAssemblyCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    InputAssemblyCreateInfo.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo ViewportStateCreateInfo{};
    ViewportStateCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    ViewportStateCreateInfo.viewportCount = 1;
    ViewportStateCreateInfo.scissorCount = 1;

    VkPipelineMultisampleStateCreateInfo MultisamplingCreateInfo{};
    MultisamplingCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    MultisamplingCreateInfo.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    MultisamplingCreateInfo.sampleShadingEnable = VK_FALSE;
    MultisamplingCreateInfo.minSampleShading = 1.0f;
    MultisamplingCreateInfo.alphaToCoverageEnable = VK_FALSE;
    MultisamplingCreateInfo.alphaToOneEnable = VK_FALSE;

    VkPipelineColorBlendAttachmentState* ColorBlendAttachments =
        PUSH_ALLOC(Scratch, VkPipelineColorBlendAttachmentState, ColorTargetFormatsCount);

    for (uint64_t i = 0; i < ColorTargetFormatsCount; ++i) {
        VkPipelineColorBlendAttachmentState* ColorBlendAttachment = &ColorBlendAttachments[i];

        ColorBlendAttachment->blendEnable = (Flags & Pipeline_NoBlend) ? VK_FALSE : VK_TRUE;

        if (Flags & Pipeline_DualSourceBlend) {
            DASSERT((RhiState->Flags & State_DualSourceBlend), "Device does not support dual-source blending");
            DASSERT(ColorTargetFormatsCount == 1 && !(Flags & Pipeline_NoBlend));
        }

        ColorBlendAttachment->srcColorBlendFactor =
            Flags & Pipeline_DualSourceBlend ? VK_BLEND_FACTOR_SRC1_COLOR : VK_BLEND_FACTOR_SRC_ALPHA;

        ColorBlendAttachment->dstColorBlendFactor = Flags & Pipeline_DualSourceBlend
                                                        ? VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR
                                                        : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;

        ColorBlendAttachment->colorBlendOp = VK_BLEND_OP_ADD;
        ColorBlendAttachment->srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        ColorBlendAttachment->dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        ColorBlendAttachment->alphaBlendOp = VK_BLEND_OP_ADD;
        ColorBlendAttachment->colorWriteMask =
            VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    }

    VkPipelineColorBlendStateCreateInfo ColorBlendingCreateInfo{};
    ColorBlendingCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    ColorBlendingCreateInfo.logicOpEnable = VK_FALSE;
    ColorBlendingCreateInfo.logicOp = VK_LOGIC_OP_COPY;
    ColorBlendingCreateInfo.attachmentCount = (uint32_t)ColorTargetFormatsCount;
    ColorBlendingCreateInfo.pAttachments = ColorTargetFormatsCount ? ColorBlendAttachments : nullptr;

    VkDynamicState* DynamicStates = PUSH_ALLOC(Scratch, VkDynamicState, 2);
    DynamicStates[0] = VK_DYNAMIC_STATE_VIEWPORT;
    DynamicStates[1] = VK_DYNAMIC_STATE_SCISSOR;

    VkPipelineDynamicStateCreateInfo DynamicStateCreateInfo{};
    DynamicStateCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    DynamicStateCreateInfo.dynamicStateCount = 2;
    DynamicStateCreateInfo.pDynamicStates = DynamicStates;

    DASSERT(ColorTargetFormatsCount <= RHI_MAX_RENDER_TARGETS);

    VkFormat* VkColorTargetFormats = PUSH_ALLOC(Scratch, VkFormat, ColorTargetFormatsCount);

    for (uint32_t i = 0; i < ColorTargetFormatsCount; ++i) {
        VkColorTargetFormats[i] = ConvertTextureFormatIntoVkFormat(ColorTargetFormats[i], nullptr);
    }

    VkPipelineRenderingCreateInfo PipelineRenderingCreateInfo{};
    PipelineRenderingCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    PipelineRenderingCreateInfo.colorAttachmentCount = ColorTargetFormatsCount;
    PipelineRenderingCreateInfo.pColorAttachmentFormats = VkColorTargetFormats;
    PipelineRenderingCreateInfo.depthAttachmentFormat = ConvertTextureFormatIntoVkFormat(DepthFormat, nullptr);

    VkDescriptorSetLayout* DescriptorSetLayouts = PUSH_ALLOC(Scratch, VkDescriptorSetLayout, 3);
    DescriptorSetLayouts[0] = RhiState->ConstantsDescriptorTable.Layout;
    DescriptorSetLayouts[1] = RhiState->TexturesDescriptorTable.Layout;
    DescriptorSetLayouts[2] = RhiState->SamplersDescriptorTable.Layout;

    VkPipelineLayoutCreateInfo PipelineLayoutCreateInfo{};
    PipelineLayoutCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    PipelineLayoutCreateInfo.setLayoutCount = 3;
    PipelineLayoutCreateInfo.pSetLayouts = DescriptorSetLayouts;

    VK_CHECK(vkCreatePipelineLayout(RhiState->Dev, &PipelineLayoutCreateInfo, RhiState->vkAlloc, &Pipeline->Layout));

    VkPipelineDepthStencilStateCreateInfo DepthStencilState{};
    DepthStencilState.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    DepthStencilState.depthTestEnable = (Flags & Pipeline_DepthTest) != 0;
    DepthStencilState.depthWriteEnable = (Flags & Pipeline_DepthWrite) != 0;
    DepthStencilState.depthCompareOp = VK_COMPARE_OP_LESS;
    DepthStencilState.depthBoundsTestEnable = false;
    DepthStencilState.stencilTestEnable = false;
    DepthStencilState.front = VkStencilOpState{};
    DepthStencilState.back = VkStencilOpState{};
    DepthStencilState.minDepthBounds = 0.0f;
    DepthStencilState.maxDepthBounds = 1.0f;

    VkGraphicsPipelineCreateInfo PipelineCreateInfo{};
    PipelineCreateInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    PipelineCreateInfo.pNext = &PipelineRenderingCreateInfo;
    PipelineCreateInfo.stageCount = 2;
    PipelineCreateInfo.pStages = Stages;
    PipelineCreateInfo.pVertexInputState = &VertexInputStateCreateInfo;
    PipelineCreateInfo.pInputAssemblyState = &InputAssemblyCreateInfo;
    PipelineCreateInfo.pViewportState = &ViewportStateCreateInfo;
    PipelineCreateInfo.pRasterizationState = &RasterizerCreateInfo;
    PipelineCreateInfo.pMultisampleState = &MultisamplingCreateInfo;
    PipelineCreateInfo.pDepthStencilState = &DepthStencilState;
    PipelineCreateInfo.pColorBlendState = &ColorBlendingCreateInfo;
    PipelineCreateInfo.pDynamicState = &DynamicStateCreateInfo;
    PipelineCreateInfo.layout = Pipeline->Layout;
    PipelineCreateInfo.subpass = 0;
    PipelineCreateInfo.basePipelineHandle = VK_NULL_HANDLE;
    PipelineCreateInfo.basePipelineIndex = -1;

    VK_CHECK(vkCreateGraphicsPipelines(RhiState->Dev, VK_NULL_HANDLE, 1, &PipelineCreateInfo, RhiState->vkAlloc, &Pipeline->Pipeline));

    VulkanNameHandle(VK_OBJECT_TYPE_PIPELINE, (uint64_t)Pipeline->Pipeline, Name);

    vkDestroyShaderModule(RhiState->Dev, VsModule, RhiState->vkAlloc);
    vkDestroyShaderModule(RhiState->Dev, PsModule, RhiState->vkAlloc);

    Scratch->At = ScratchMark;

    return Pipeline;
}

static void
RhiDestroyGraphicsPipeline(rhi_graphics_pipeline Pipeline)
{
    vkDestroyPipeline(RhiState->Dev, Pipeline->Pipeline, RhiState->vkAlloc);
    vkDestroyPipelineLayout(RhiState->Dev, Pipeline->Layout, RhiState->vkAlloc);
    *Pipeline = rhi_graphics_pipeline_data{};
}
