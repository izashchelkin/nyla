static void
RhiSetFrameConstant(rhi_cmdlist Cmd, byteview Data)
{
    DASSERT(Data.Size <= RhiState->Limits.FrameConstantSize);

    memcpy(RhiMapBuffer(Cmd->Constants), Data.Data, Data.Size);
}

static void
RhiSetPassConstant(rhi_cmdlist Cmd, byteview Data)
{
    DASSERT(Cmd->PassCount < RhiState->Limits.MaxPassCount && Data.Size <= RhiState->Limits.PassConstantSize);

    memcpy(RhiMapBuffer(Cmd->Constants) + Cmd->PassConstantHead, Data.Data, Data.Size);
}

static void
RhiSetDrawConstant(rhi_cmdlist Cmd, byteview Data)
{
    DASSERT(Cmd->DrawCount < RhiState->Limits.MaxDrawCount && Data.Size <= RhiState->Limits.DrawConstantSize);

    memcpy(RhiMapBuffer(Cmd->Constants) + Cmd->DrawConstantHead, Data.Data, Data.Size);
}

static void
RhiCmdBindGraphicsPipeline(rhi_cmdlist Cmd, rhi_graphics_pipeline Pipeline)
{
    DASSERT(Cmd->CommandBuffer && Pipeline && Pipeline->Pipeline);

    Cmd->BoundGraphicsPipeline = Pipeline;

    if (!Cmd->Render)
        return;

    [Cmd->Render setRenderPipelineState:Pipeline->Pipeline];
    [Cmd->Render setDepthStencilState:Pipeline->DepthState];
    [Cmd->Render setCullMode:Pipeline->CullMode];
    [Cmd->Render setFrontFacingWinding:Pipeline->Winding];
}

static void
RhiCmdBindVertexBuffers(alloc* Scratch, rhi_cmdlist Cmd, uint32_t FirstBinding, rhi_buffer* Buffers, uint32_t Count,
                        uint64_t* Offsets)
{
    DASSERT(Cmd->CommandBuffer && FirstBinding <= COUNT(Cmd->VertexBuffers) &&
            Count <= COUNT(Cmd->VertexBuffers) - FirstBinding);

    for (uint32_t i = 0; i < Count; ++i) {
        DASSERT(Offsets[i] < Buffers[i]->Size);

        Cmd->VertexBuffers[FirstBinding + i] = Buffers[i];
        Cmd->VertexOffsets[FirstBinding + i] = Offsets[i];

        if (Cmd->Render)
            [Cmd->Render setVertexBuffer:Buffers[i]->Buffer offset:Offsets[i] atIndex:8 + FirstBinding + i];
    }
}

static void
RhiCmdBindIndexBuffer(rhi_cmdlist Cmd, rhi_buffer Buffer, uint64_t Offset)
{
    DASSERT(Offset < Buffer->Size && !(Offset % 4));

    Cmd->IndexBuffer = Buffer;
    Cmd->IndexOffset = Offset;
}

static void
MetalBeginRender(rhi_cmdlist Cmd)
{
    if (Cmd->Render)
        return;

    DASSERT(Cmd->Pass);

    MetalEndBlit(Cmd);
    Cmd->Render = [Cmd->CommandBuffer renderCommandEncoderWithDescriptor:Cmd->Pass];
    MetalCheck(Cmd->Render, nil);

    if (Cmd->Flags & MetalFlag_FencePending)
        [Cmd->Render waitForFence:Cmd->Fence beforeStages:MTLRenderStageVertex];
#if RHI_NAMES
    Cmd->Render.label = Cmd->PassName;
#endif
    if (Cmd->BoundGraphicsPipeline)
        RhiCmdBindGraphicsPipeline(Cmd, Cmd->BoundGraphicsPipeline);

    for (uint32_t i = 0; i < COUNT(Cmd->VertexBuffers); ++i) {
        if (Cmd->VertexBuffers[i])
            [Cmd->Render setVertexBuffer:Cmd->VertexBuffers[i]->Buffer offset:Cmd->VertexOffsets[i] atIndex:8 + i];
    }

    [Cmd->Render setVertexBuffer:RhiState->TextureTable offset:0 atIndex:3];
    [Cmd->Render setFragmentBuffer:RhiState->TextureTable offset:0 atIndex:3];
    [Cmd->Render setVertexBuffer:RhiState->SamplerTable offset:0 atIndex:4];
    [Cmd->Render setFragmentBuffer:RhiState->SamplerTable offset:0 atIndex:4];

    for (uint32_t i = 0; i < RhiState->Limits.SampledTextureViewsCount; ++i) {
        if (RhiState->SampledTextureViews[i].View)
            [Cmd->Render useResource:RhiState->SampledTextureViews[i].View
                               usage:MTLResourceUsageRead
                              stages:MTLRenderStageVertex | MTLRenderStageFragment];
    }

    id<MTLTexture> Size = Cmd->Pass.colorAttachments[0].texture;
    if (!Size)
        Size = Cmd->Pass.depthAttachment.texture;

    [Cmd->Render setViewport:MTLViewport{0, 0, (double)Size.width, (double)Size.height, 0, 1}];
    [Cmd->Render setScissorRect:MTLScissorRect{0, 0, Size.width, Size.height}];
}

static void
MetalDrawConstants(rhi_cmdlist Cmd)
{
    DASSERT(Cmd->Pass && Cmd->BoundGraphicsPipeline && Cmd->DrawCount < RhiState->Limits.MaxDrawCount);

    MetalBeginRender(Cmd);

    uint64_t Offsets[3] = {0, Cmd->PassConstantHead, Cmd->DrawConstantHead};

    for (uint32_t i = 0; i < 3; ++i) {
        [Cmd->Render setVertexBuffer:Cmd->Constants->Buffer offset:Offsets[i] atIndex:i];
        [Cmd->Render setFragmentBuffer:Cmd->Constants->Buffer offset:Offsets[i] atIndex:i];
    }

    Cmd->DrawConstantHead += CbvOffset(RhiState->Limits.DrawConstantSize);
    ++Cmd->DrawCount;
}

static void
RhiCmdDraw(rhi_cmdlist Cmd, uint32_t VertexCount, uint32_t InstanceCount, uint32_t FirstVertex, uint32_t FirstInstance)
{
    MetalDrawConstants(Cmd);
    [Cmd->Render drawPrimitives:MTLPrimitiveTypeTriangle
                    vertexStart:FirstVertex
                    vertexCount:VertexCount
                  instanceCount:InstanceCount
                   baseInstance:FirstInstance];
}

static void
RhiCmdDrawIndexed(rhi_cmdlist Cmd, uint32_t IndexCount, int32_t VertexOffset, uint32_t InstanceCount,
                  uint32_t FirstIndex, uint32_t FirstInstance)
{
    DASSERT(Cmd->IndexBuffer && Cmd->IndexOffset + ((uint64_t)FirstIndex + IndexCount) * 4 <= Cmd->IndexBuffer->Size);

    MetalDrawConstants(Cmd);
    [Cmd->Render drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                            indexCount:IndexCount
                             indexType:MTLIndexTypeUInt32
                           indexBuffer:Cmd->IndexBuffer->Buffer
                     indexBufferOffset:Cmd->IndexOffset + (uint64_t)FirstIndex * 4
                         instanceCount:InstanceCount
                            baseVertex:VertexOffset
                          baseInstance:FirstInstance];
}

static MTLVertexFormat
MetalVertexFormat(rhi_vertex_format Format)
{
    switch (Format) {
    case R32G32B32A32Float: {
        return MTLVertexFormatFloat4;
    } break;

    case R32G32B32Float: {
        return MTLVertexFormatFloat3;
    } break;

    case R32G32Float: {
        return MTLVertexFormatFloat2;
    } break;

    case R32G32B32A32Uint: {
        return MTLVertexFormatUInt4;
    } break;

    case R32G32B32Uint: {
        return MTLVertexFormatUInt3;
    } break;

    case R32Uint: {
        return MTLVertexFormatUInt;
    } break;
    }

    DASSERT(false);

    return MTLVertexFormatInvalid;
}

static rhi_graphics_pipeline
RhiCreateGraphicsPipeline(alloc* Scratch, const char* Name, rhi_shader VertexShader, rhi_shader PixelShader,
                          rhi_vertex_binding_desc* Bindings, uint64_t BindingCount,
                          rhi_vertex_attribute_desc* Attributes, uint64_t AttributeCount,
                          rhi_texture_format* ColorFormats, uint64_t ColorCount, rhi_pipeline_flags Flags,
                          rhi_texture_format DepthFormat)
{
    DASSERT(ColorCount <= RHI_MAX_RENDER_TARGETS && VertexShader && PixelShader);

    rhi_graphics_pipeline Pipeline = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.GraphicsPipelinesCount; ++i) {
        if (!RhiState->GraphicsPipelines[i].Pipeline) {
            Pipeline = &RhiState->GraphicsPipelines[i];
            break;
        }
    }

    DASSERT(Pipeline, "Metal graphics pipeline pool exhausted");

    MTLRenderPipelineDescriptor* Desc = [[MTLRenderPipelineDescriptor alloc] init];
    Desc.vertexFunction = VertexShader->Function;
    Desc.fragmentFunction = PixelShader->Function;
#if RHI_NAMES
    Desc.label = MetalString(Name);
#endif
    MTLVertexDescriptor* VertexDesc = [MTLVertexDescriptor vertexDescriptor];

    for (uint64_t i = 0; i < BindingCount; ++i) {
        DASSERT(Bindings[i].Binding < 23 && Bindings[i].Stride);

        MTLVertexBufferLayoutDescriptor* Layout = VertexDesc.layouts[8 + Bindings[i].Binding];
        Layout.stride = Bindings[i].Stride;
        Layout.stepFunction =
            Bindings[i].InputRate == PerInstance ? MTLVertexStepFunctionPerInstance : MTLVertexStepFunctionPerVertex;

        Layout.stepRate = 1;
    }

    for (uint64_t i = 0; i < AttributeCount; ++i) {
        rhi_vertex_attribute_desc* Attribute = &Attributes[i];
        NSUInteger Location = NSNotFound;

        for (MTLAttribute* Input in VertexShader->Function.stageInputAttributes) {
            const char* Semantic = [Input.name UTF8String];
            if (strlen(Semantic) == Attribute->Semantic.Size &&
                !memcmp(Semantic, Attribute->Semantic.Data, Attribute->Semantic.Size))
                Location = Input.attributeIndex;
        }

        ASSERT_ALWAYS(Location != NSNotFound && Attribute->Binding < 23,
                      "MSL vertex attribute name must match the RHI semantic");

        VertexDesc.attributes[Location].format = MetalVertexFormat(Attribute->Format);
        VertexDesc.attributes[Location].offset = Attribute->Offset;
        VertexDesc.attributes[Location].bufferIndex = 8 + Attribute->Binding;
    }

    Desc.vertexDescriptor = VertexDesc;

    for (uint64_t i = 0; i < ColorCount; ++i) {
        MTLRenderPipelineColorAttachmentDescriptor* Attachment = Desc.colorAttachments[i];
        Attachment.pixelFormat = MetalTextureFormat(ColorFormats[i]);
        Attachment.blendingEnabled = !(Flags & Pipeline_NoBlend);

        if (Flags & Pipeline_DualSourceBlend)
            DASSERT(ColorCount == 1 && !(Flags & Pipeline_NoBlend));

        Attachment.sourceRGBBlendFactor =
            Flags & Pipeline_DualSourceBlend ? MTLBlendFactorSource1Color : MTLBlendFactorSourceAlpha;

        Attachment.destinationRGBBlendFactor =
            Flags & Pipeline_DualSourceBlend ? MTLBlendFactorOneMinusSource1Color : MTLBlendFactorOneMinusSourceAlpha;

        Attachment.sourceAlphaBlendFactor = MTLBlendFactorOne;
        Attachment.destinationAlphaBlendFactor = MTLBlendFactorZero;
    }

    if (DepthFormat != TextureFormatNone) {
        Desc.depthAttachmentPixelFormat = MetalTextureFormat(DepthFormat);

        if (DepthFormat == D32_Float_S8_UINT)
            Desc.stencilAttachmentPixelFormat = MetalTextureFormat(DepthFormat);
    }

    NSError* Error = nil;
    Pipeline->Pipeline = [RhiState->Dev newRenderPipelineStateWithDescriptor:Desc error:&Error];
    [Desc release];
    MetalCheck(Pipeline->Pipeline, Error);

    MTLDepthStencilDescriptor* Depth = [[MTLDepthStencilDescriptor alloc] init];
    Depth.depthCompareFunction = Flags & Pipeline_DepthTest ? MTLCompareFunctionLess : MTLCompareFunctionAlways;
    Depth.depthWriteEnabled = (Flags & Pipeline_DepthTest) && (Flags & Pipeline_DepthWrite);
    Pipeline->DepthState = [RhiState->Dev newDepthStencilStateWithDescriptor:Depth];
    [Depth release];
    MetalCheck(Pipeline->DepthState, nil);
    Pipeline->CullMode = Flags & Pipeline_CullFront  ? MTLCullModeFront
                         : Flags & Pipeline_CullBack ? MTLCullModeBack
                                                     : MTLCullModeNone;

    Pipeline->Winding = Flags & Pipeline_CCW ? MTLWindingCounterClockwise : MTLWindingClockwise;

    return Pipeline;
}

static void
RhiDestroyGraphicsPipeline(rhi_graphics_pipeline Pipeline)
{
    [Pipeline->Pipeline release];
    [Pipeline->DepthState release];
    *Pipeline = rhi_graphics_pipeline_data{};
}
