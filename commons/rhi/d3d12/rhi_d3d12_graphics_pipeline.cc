static void
RhiSetFrameConstant(rhi_cmdlist Cmd, byteview Data)
{
    DASSERT(Data.Size <= RhiState->Limits.FrameConstantSize);

    memcpy(RhiMapBuffer(RhiState->ConstantsBuffer) + Cmd->FrameConstantHead, Data.Data, Data.Size);
}

static void
RhiSetPassConstant(rhi_cmdlist Cmd, byteview Data)
{
    DASSERT(Data.Size <= RhiState->Limits.PassConstantSize);

    memcpy(RhiMapBuffer(RhiState->ConstantsBuffer) + Cmd->PassConstantHead, Data.Data, Data.Size);
}

static void
RhiSetDrawConstant(rhi_cmdlist Cmd, byteview Data)
{
    DASSERT(Data.Size <= RhiState->Limits.DrawConstantSize);

    memcpy(RhiMapBuffer(RhiState->ConstantsBuffer) + Cmd->DrawConstantHead, Data.Data, Data.Size);
}

static void
RhiCmdBindGraphicsPipeline(rhi_cmdlist Cmd, rhi_graphics_pipeline Pipeline)
{
    Cmd->List->SetPipelineState(Pipeline->Pso);
    Cmd->List->SetGraphicsRootSignature(RhiState->RootSignature);
    Cmd->List->SetGraphicsRootDescriptorTable(3, SrvGpuHandle(0));
    Cmd->List->SetGraphicsRootDescriptorTable(4, SamplerGpuHandle(0));

    Cmd->BoundGraphicsPipeline = Pipeline;

    for (uint32_t i = 0; i < COUNT(Cmd->VertexViews); ++i) {
        if (!(Cmd->VertexBindingMask & (1u << i)))
            continue;

        Cmd->VertexViews[i].StrideInBytes = Pipeline->VertexStrides[i];
        Cmd->List->IASetVertexBuffers(i, 1, &Cmd->VertexViews[i]);
    }
}

static void
RhiCmdBindVertexBuffers(alloc* Scratch, rhi_cmdlist Cmd, uint32_t FirstBinding, rhi_buffer* Buffers, uint32_t Count,
                        uint64_t* Offsets)
{
    DASSERT(FirstBinding <= COUNT(Cmd->VertexViews) && Count <= COUNT(Cmd->VertexViews) - FirstBinding);
    rhi_graphics_pipeline Pipeline = Cmd->BoundGraphicsPipeline;
    D3D12_VERTEX_BUFFER_VIEW* Views = Cmd->VertexViews + FirstBinding;

    for (uint32_t i = 0; i < Count; ++i) {
        rhi_buffer Buffer = Buffers[i];
        DASSERT(Offsets[i] < Buffer->Size);
        D3D12EnsureBufferState(Cmd, Buffer, BufferState_Vertex);

        uint32_t Binding = FirstBinding + i;
        Views[i].BufferLocation = Buffer->GpuAddress + Offsets[i];
        Views[i].SizeInBytes    = (UINT)(Buffer->Size - Offsets[i]);
        Views[i].StrideInBytes  = Pipeline ? Pipeline->VertexStrides[Binding] : 0;
        Cmd->VertexBindingMask |= 1u << Binding;
    }

    Cmd->List->IASetVertexBuffers(FirstBinding, Count, Views);
}

static void
RhiCmdBindIndexBuffer(rhi_cmdlist Cmd, rhi_buffer Buffer, uint64_t Offset)
{
    D3D12EnsureBufferState(Cmd, Buffer, BufferState_Index);

    D3D12_INDEX_BUFFER_VIEW View{};
    View.BufferLocation = Buffer->GpuAddress + Offset;
    View.SizeInBytes    = (UINT)(Buffer->Size - Offset);
    View.Format         = DXGI_FORMAT_R32_UINT;

    Cmd->List->IASetIndexBuffer(&View);
}

static void
CmdBindDrawConstants(rhi_cmdlist_data* Cmd)
{
    D3D12_GPU_VIRTUAL_ADDRESS Base = RhiState->ConstantsBuffer->GpuAddress;

    Cmd->List->SetGraphicsRootConstantBufferView(0, Base + Cmd->FrameConstantHead);
    Cmd->List->SetGraphicsRootConstantBufferView(1, Base + Cmd->PassConstantHead);
    Cmd->List->SetGraphicsRootConstantBufferView(2, Base + Cmd->DrawConstantHead);
}

static void
RhiCmdDraw(rhi_cmdlist Cmd, uint32_t VertexCount, uint32_t InstanceCount, uint32_t FirstVertex, uint32_t FirstInstance)
{
    CmdBindDrawConstants(Cmd);
    Cmd->List->DrawInstanced(VertexCount, InstanceCount, FirstVertex, FirstInstance);
    Cmd->DrawConstantHead += CbvOffset(RhiState->Limits.DrawConstantSize);
}

static void
RhiCmdDrawIndexed(rhi_cmdlist Cmd, uint32_t IndexCount, int32_t VertexOffset, uint32_t InstanceCount,
                  uint32_t FirstIndex, uint32_t FirstInstance)
{
    CmdBindDrawConstants(Cmd);
    Cmd->List->DrawIndexedInstanced(IndexCount, InstanceCount, FirstIndex, VertexOffset, FirstInstance);
    Cmd->DrawConstantHead += CbvOffset(RhiState->Limits.DrawConstantSize);
}

static void
ParseSemantic(alloc* Scratch, byteview Semantic, const char** OutName, uint32_t* OutIndex)
{
    uint32_t Split = (uint32_t)Semantic.Size;

    while (Split > 0) {
        char c = (char)Semantic.Data[Split - 1];
        if (c >= '0' && c <= '9')
            --Split;
        else
            break;
    }

    uint32_t Index = 0;

    for (uint32_t i = Split; i < Semantic.Size; ++i)
        Index = Index * 10 + (uint32_t)(Semantic.Data[i] - '0');

    char* Name = PUSH_ALLOC(Scratch, char, Split + 1);
    memcpy(Name, Semantic.Data, Split);
    Name[Split] = 0;

    *OutName = Name;
    *OutIndex = Index;
}

static rhi_graphics_pipeline
RhiCreateGraphicsPipeline(alloc* Scratch, const char* Name, rhi_shader VertexShader, rhi_shader PixelShader,
                          rhi_vertex_binding_desc* VertexBindings, uint64_t VertexBindingsCount,
                          rhi_vertex_attribute_desc* VertexAttributes, uint64_t VertexAttributesCount,
                          rhi_texture_format* ColorTargetFormats, uint64_t ColorTargetFormatsCount,
                          rhi_pipeline_flags Flags, rhi_texture_format DepthFormat)
{
    uint8_t* ScratchMark = Scratch->At;

    rhi_graphics_pipeline_data* Pipeline = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.GraphicsPipelinesCount; ++i) {
        if (!(RhiState->GraphicsPipelines[i].Flags & D3D12Flag_Used)) {
            Pipeline = &RhiState->GraphicsPipelines[i];
            break;
        }
    }

    DASSERT(Pipeline, "d3d12 graphics pipeline pool exhausted");

    memset(Pipeline, 0, sizeof(*Pipeline));
    Pipeline->Flags = D3D12Flag_Used;

    DASSERT(VertexBindingsCount <= D3D12_VERTEX_BINDINGS);
    for (uint32_t i = 0; i < VertexBindingsCount; ++i) {
        uint32_t Binding = VertexBindings[i].Binding;
        DASSERT(Binding < D3D12_VERTEX_BINDINGS);
        Pipeline->VertexStrides[Binding] = VertexBindings[i].Stride;
    }

    D3D12_INPUT_ELEMENT_DESC* InputElements = PUSH_ALLOC(Scratch, D3D12_INPUT_ELEMENT_DESC, VertexAttributesCount);

    for (uint32_t i = 0; i < VertexAttributesCount; ++i) {
        rhi_vertex_attribute_desc* Attribute = &VertexAttributes[i];

        const char* SemanticName = nullptr;
        uint32_t SemanticIndex = 0;
        ParseSemantic(Scratch, Attribute->Semantic, &SemanticName, &SemanticIndex);

        D3D12_INPUT_CLASSIFICATION Classification = D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
        uint32_t StepRate = 0;

        for (uint32_t b = 0; b < VertexBindingsCount; ++b) {
            if (VertexBindings[b].Binding == Attribute->Binding && VertexBindings[b].InputRate == PerInstance) {
                Classification = D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA;
                StepRate = 1;
                break;
            }
        }

        InputElements[i].SemanticName = SemanticName;
        InputElements[i].SemanticIndex = SemanticIndex;
        InputElements[i].Format = ConvertVertexFormatIntoDxgiFormat(Attribute->Format);
        InputElements[i].InputSlot = Attribute->Binding;
        InputElements[i].AlignedByteOffset = Attribute->Offset;
        InputElements[i].InputSlotClass = Classification;
        InputElements[i].InstanceDataStepRate = StepRate;
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC Desc{};
    Desc.pRootSignature = RhiState->RootSignature;

    Desc.VS = VertexShader->Bytecode;
    Desc.PS = PixelShader->Bytecode;

    Desc.InputLayout.pInputElementDescs = InputElements;
    Desc.InputLayout.NumElements = (UINT)VertexAttributesCount;

    D3D12_RASTERIZER_DESC Rasterizer{};
    Rasterizer.FillMode = D3D12_FILL_MODE_SOLID;

    if (Flags & Pipeline_CullFront)
        Rasterizer.CullMode = D3D12_CULL_MODE_FRONT;
    else if (Flags & Pipeline_CullBack)
        Rasterizer.CullMode = D3D12_CULL_MODE_BACK;
    else
        Rasterizer.CullMode = D3D12_CULL_MODE_NONE;

    Rasterizer.FrontCounterClockwise = (Flags & Pipeline_CCW) != 0;
    Rasterizer.DepthBias = D3D12_DEFAULT_DEPTH_BIAS;
    Rasterizer.DepthBiasClamp = D3D12_DEFAULT_DEPTH_BIAS_CLAMP;
    Rasterizer.SlopeScaledDepthBias = D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS;
    Rasterizer.DepthClipEnable = TRUE;
    Rasterizer.MultisampleEnable = FALSE;
    Rasterizer.AntialiasedLineEnable = FALSE;
    Rasterizer.ForcedSampleCount = 0;
    Rasterizer.ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;
    Desc.RasterizerState = Rasterizer;

    D3D12_BLEND_DESC Blend{};
    Blend.AlphaToCoverageEnable = FALSE;
    Blend.IndependentBlendEnable = FALSE;
    Blend.RenderTarget[0].BlendEnable = (Flags & Pipeline_NoBlend) == 0;
    Blend.RenderTarget[0].LogicOpEnable = FALSE;

    if (Flags & Pipeline_DualSourceBlend)
        DASSERT(ColorTargetFormatsCount == 1 && !(Flags & Pipeline_NoBlend));

    Blend.RenderTarget[0].SrcBlend = Flags & Pipeline_DualSourceBlend ? D3D12_BLEND_SRC1_COLOR : D3D12_BLEND_SRC_ALPHA;
    Blend.RenderTarget[0].DestBlend =
        Flags & Pipeline_DualSourceBlend ? D3D12_BLEND_INV_SRC1_COLOR : D3D12_BLEND_INV_SRC_ALPHA;

    Blend.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
    Blend.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
    Blend.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ZERO;
    Blend.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
    Blend.RenderTarget[0].LogicOp = D3D12_LOGIC_OP_NOOP;
    Blend.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    Desc.BlendState = Blend;

    D3D12_DEPTH_STENCIL_DESC DepthStencil{};
    DepthStencil.DepthEnable = (Flags & Pipeline_DepthTest) != 0;
    DepthStencil.DepthWriteMask =
        (Flags & Pipeline_DepthWrite) ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;

    DepthStencil.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
    DepthStencil.StencilEnable = FALSE;
    Desc.DepthStencilState = DepthStencil;

    DASSERT(ColorTargetFormatsCount <= RHI_MAX_RENDER_TARGETS);

    Desc.SampleMask = UINT_MAX;
    Desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    Desc.NumRenderTargets = (UINT)ColorTargetFormatsCount;

    for (uint32_t i = 0; i < ColorTargetFormatsCount; ++i)
        Desc.RTVFormats[i] = ConvertTextureFormatIntoDxgiFormat(ColorTargetFormats[i]);

    Desc.DSVFormat = ConvertTextureFormatIntoDxgiFormat(DepthFormat);
    Desc.SampleDesc.Count = 1;
    Desc.NodeMask = 0;

    D3D12_CHECK(RhiState->Dev->CreateGraphicsPipelineState(&Desc, IID_ID3D12PipelineState, (void**)&Pipeline->Pso));

    D3D12NameObject(Pipeline->Pso, Name);

    Scratch->At = ScratchMark;

    return Pipeline;
}

static void
RhiDestroyGraphicsPipeline(rhi_graphics_pipeline Pipeline)
{
    Pipeline->Pso->Release();
    *Pipeline = rhi_graphics_pipeline_data{};
}
