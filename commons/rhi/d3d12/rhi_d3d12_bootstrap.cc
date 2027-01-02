static void
CreateRootSignature()
{
    D3D12_ROOT_PARAMETER Parameters[5]{};

    for (uint32_t i = 0; i < 3; ++i) {
        Parameters[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        Parameters[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
        Parameters[i].Descriptor.ShaderRegister = i;
        Parameters[i].Descriptor.RegisterSpace = 0;
    }

    D3D12_DESCRIPTOR_RANGE SrvRange{};
    SrvRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    SrvRange.NumDescriptors = RhiState->Limits.SampledTextureViewsCount;
    SrvRange.BaseShaderRegister = 0;
    SrvRange.RegisterSpace = 1;
    SrvRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    Parameters[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    Parameters[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    Parameters[3].DescriptorTable.NumDescriptorRanges = 1;
    Parameters[3].DescriptorTable.pDescriptorRanges = &SrvRange;

    D3D12_DESCRIPTOR_RANGE SamplerRange{};
    SamplerRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
    SamplerRange.NumDescriptors = RhiState->Limits.SamplersCount;
    SamplerRange.BaseShaderRegister = 0;
    SamplerRange.RegisterSpace = 2;
    SamplerRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    Parameters[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    Parameters[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    Parameters[4].DescriptorTable.NumDescriptorRanges = 1;
    Parameters[4].DescriptorTable.pDescriptorRanges = &SamplerRange;

    D3D12_ROOT_SIGNATURE_DESC Desc{};
    Desc.NumParameters = COUNT(Parameters);
    Desc.pParameters = Parameters;
    Desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    ID3DBlob* Signature = nullptr;
    ID3DBlob* Error = nullptr;
    D3D12_CHECK(D3D12SerializeRootSignature(&Desc, D3D_ROOT_SIGNATURE_VERSION_1, &Signature, &Error));

    D3D12_CHECK(RhiState->Dev->CreateRootSignature(0, Signature->GetBufferPointer(), Signature->GetBufferSize(),
                                                   IID_ID3D12RootSignature, (void**)&RhiState->RootSignature));

    Signature->Release();
}

#if RHI_VALIDATIONS
static void CALLBACK
DebugMessageCallback(D3D12_MESSAGE_CATEGORY Category, D3D12_MESSAGE_SEVERITY Severity, D3D12_MESSAGE_ID Id, LPCSTR Description,
                     void* Context)
{
    if (Severity <= D3D12_MESSAGE_SEVERITY_ERROR)
        LOG("D3D12 error %d: %s", (int)Id, Description);
}
#endif

static void
RhiBootstrap(alloc* Scratch, rhi_init_desc* Config)
{
    DASSERT(!RhiState && Config);

    uint8_t* ScratchMark = Scratch->At;

    RhiState = PUSH_ALLOC(&PermanentAlloc, rhi_state, 1);
    RhiState->ClearColor[3] = 1.0f;
    RhiState->Limits = Config->Limits;
    RhiState->PreserveOutput = Config->PreserveOutput;

    RhiState->CmdLists = PUSH_ALLOC(&PermanentAlloc, rhi_cmdlist_data, RhiState->Limits.CmdListsCount);
    RhiState->Buffers = PUSH_ALLOC(&PermanentAlloc, rhi_buffer_data, RhiState->Limits.BuffersCount);
    RhiState->Textures = PUSH_ALLOC(&PermanentAlloc, rhi_texture_data, RhiState->Limits.TexturesCount);
    RhiState->Heaps = PUSH_ALLOC(&PermanentAlloc, rhi_heap_data, RhiState->Limits.HeapsCount);
    RhiState->SampledTextureViews = PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, RhiState->Limits.SampledTextureViewsCount);
    RhiState->RenderTargetViews =
        PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, RhiState->Limits.RenderTargetViewsCount + 16);

    RhiState->DepthStencilViews = PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, RhiState->Limits.DepthStencilViewsCount);
    RhiState->Samplers = PUSH_ALLOC(&PermanentAlloc, rhi_sampler_data, RhiState->Limits.SamplersCount);
    RhiState->Shaders = PUSH_ALLOC(&PermanentAlloc, rhi_shader_data, RhiState->Limits.ShadersCount);
    RhiState->GraphicsPipelines =
        PUSH_ALLOC(&PermanentAlloc, rhi_graphics_pipeline_data, RhiState->Limits.GraphicsPipelinesCount);

    RhiState->ComputePipelines = PUSH_ALLOC(&PermanentAlloc, rhi_compute_pipeline_data, RhiState->Limits.ComputePipelinesCount);
    RhiState->AccelerationStructures =
        PUSH_ALLOC(&PermanentAlloc, rhi_acceleration_structure_data, RhiState->Limits.AccelerationStructuresCount);

#if RHI_VALIDATIONS
    {
        ID3D12Debug* Debug = nullptr;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_ID3D12Debug, (void**)&Debug))) {
            Debug->EnableDebugLayer();
            Debug->Release();
            LOG("D3D12 debug layer enabled");
        } else {
            LOG("D3D12 debug layer unavailable (install the Graphics Tools feature)");
        }
    }
#endif

    D3D12_CHECK(CreateDXGIFactory2(0, IID_IDXGIFactory4, (void**)&RhiState->Factory));

    CreateAdapterDevice();
    ASSERT_ALWAYS(RhiState->Dev, "no capable D3D12 adapter found");

#if RHI_VALIDATIONS
    {
        ID3D12InfoQueue* InfoQueue = nullptr;
        if (SUCCEEDED(RhiState->Dev->QueryInterface(IID_ID3D12InfoQueue, (void**)&InfoQueue))) {
            D3D12_CHECK(InfoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, TRUE));
            D3D12_CHECK(InfoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, TRUE));
            InfoQueue->Release();
        }

        ID3D12InfoQueue1* Messages = nullptr;
        if (SUCCEEDED(RhiState->Dev->QueryInterface(IID_ID3D12InfoQueue1, (void**)&Messages))) {
            DWORD Cookie = 0;
            D3D12_CHECK(Messages->RegisterMessageCallback(DebugMessageCallback, D3D12_MESSAGE_CALLBACK_FLAG_NONE, nullptr, &Cookie));
            Messages->Release();
        }
    }
#endif

    RhiState->Capabilities.Flags |= Capability_Compute;

    D3D12_FEATURE_DATA_D3D12_OPTIONS5 Raytracing{};
    D3D12_FEATURE_DATA_SHADER_MODEL ShaderModel{};
    ShaderModel.HighestShaderModel = D3D_SHADER_MODEL_6_5;
    if (Config->EnableRayTracing && DeviceGetGraphicsLimits().RayQuery &&
        SUCCEEDED(RhiState->Dev->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &Raytracing, sizeof(Raytracing))) &&
        Raytracing.RaytracingTier >= D3D12_RAYTRACING_TIER_1_1 &&
        SUCCEEDED(RhiState->Dev->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &ShaderModel, sizeof(ShaderModel))) &&
        ShaderModel.HighestShaderModel >= D3D_SHADER_MODEL_6_5 &&
        SUCCEEDED(RhiState->Dev->QueryInterface(IID_ID3D12Device5, (void**)&RhiState->RaytracingDevice)))
        RhiState->Capabilities.Flags |= Capability_RayQuery;

    D3D12CreateComputeRootSignature();

    {
        D3D12_COMMAND_QUEUE_DESC QueueDesc{};
        QueueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        QueueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        D3D12_CHECK(
            RhiState->Dev->CreateCommandQueue(&QueueDesc, IID_ID3D12CommandQueue, (void**)&RhiState->GraphicsQueue.Queue));

        RhiState->GraphicsQueue.Type = QueueType_Graphics;
        RhiState->GraphicsQueue.FenceValue = 0;
        RhiState->GraphicsQueue.FenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        D3D12_CHECK(
            RhiState->Dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_ID3D12Fence, (void**)&RhiState->GraphicsQueue.Fence));
    }

    uint64_t TimestampFrequency = 0;
    if (SUCCEEDED(RhiState->GraphicsQueue.Queue->GetTimestampFrequency(&TimestampFrequency)) && TimestampFrequency) {
        D3D12_QUERY_HEAP_DESC HeapDesc{};
        HeapDesc.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
        HeapDesc.Count = GPU_TIMESTAMP_COUNT;
        D3D12_CHECK(RhiState->Dev->CreateQueryHeap(&HeapDesc, IID_ID3D12QueryHeap, (void**)&RhiState->GpuTimestamps));

        D3D12_HEAP_PROPERTIES HeapProps{};
        HeapProps.Type = D3D12_HEAP_TYPE_READBACK;
        HeapProps.CreationNodeMask = 1;
        HeapProps.VisibleNodeMask = 1;

        D3D12_RESOURCE_DESC Desc{};
        Desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        Desc.Width = GPU_TIMESTAMP_COUNT * sizeof(uint64_t);
        Desc.Height = 1;
        Desc.DepthOrArraySize = 1;
        Desc.MipLevels = 1;
        Desc.Format = DXGI_FORMAT_UNKNOWN;
        Desc.SampleDesc.Count = 1;
        Desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        D3D12_CHECK(RhiState->Dev->CreateCommittedResource(&HeapProps, D3D12_HEAP_FLAG_NONE, &Desc,
                                                           D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_ID3D12Resource,
                                                           (void**)&RhiState->GpuTimestampReadback));

        D3D12NameObject(RhiState->GpuTimestamps, "GPU frame timestamps");
        D3D12NameObject(RhiState->GpuTimestampReadback, "GPU frame timestamps readback");
        RhiState->GpuTimestampFrequency = TimestampFrequency;
    }

    {
        D3D12_DESCRIPTOR_HEAP_DESC RtvDesc{};
        RtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        RtvDesc.NumDescriptors = RhiState->Limits.RenderTargetViewsCount + 16;
        D3D12_CHECK(RhiState->Dev->CreateDescriptorHeap(&RtvDesc, IID_ID3D12DescriptorHeap, (void**)&RhiState->RtvHeap));
        RhiState->RtvDescriptorSize = RhiState->Dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

        D3D12_DESCRIPTOR_HEAP_DESC DsvDesc{};
        DsvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
        DsvDesc.NumDescriptors = RhiState->Limits.DepthStencilViewsCount;
        D3D12_CHECK(RhiState->Dev->CreateDescriptorHeap(&DsvDesc, IID_ID3D12DescriptorHeap, (void**)&RhiState->DsvHeap));
        RhiState->DsvDescriptorSize = RhiState->Dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);

        D3D12_DESCRIPTOR_HEAP_DESC SrvDesc{};
        SrvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        SrvDesc.NumDescriptors = RhiState->Limits.SampledTextureViewsCount;
        SrvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        D3D12_CHECK(RhiState->Dev->CreateDescriptorHeap(&SrvDesc, IID_ID3D12DescriptorHeap, (void**)&RhiState->SrvHeap));
        RhiState->SrvDescriptorSize = RhiState->Dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

        D3D12_DESCRIPTOR_HEAP_DESC SamplerDesc{};
        SamplerDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER;
        SamplerDesc.NumDescriptors = RhiState->Limits.SamplersCount;
        SamplerDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        D3D12_CHECK(RhiState->Dev->CreateDescriptorHeap(&SamplerDesc, IID_ID3D12DescriptorHeap, (void**)&RhiState->SamplerHeap));
        RhiState->SamplerDescriptorSize = RhiState->Dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
    }

    CreateRootSignature();

    {
        uint64_t BufferSize = 0;
        BufferSize += CbvOffset(RhiState->Limits.FrameConstantSize);
        BufferSize += RhiState->Limits.MaxPassCount * CbvOffset(RhiState->Limits.PassConstantSize);
        BufferSize += RhiState->Limits.MaxDrawCount * CbvOffset(RhiState->Limits.DrawConstantSize);

        DLOG("Constants Buffer Size: %" PRIu64 "kb", CEIL_DIV(BufferSize, 1 << 10));

        RhiState->ConstantsBuffer = RhiCreateBuffer("Draw Constants", BufferSize, BufferUsage_Uniform, MemoryUsage_CpuToGpu);
    }

    RhiState->GraphicsQueue.Cmd = RhiCreateCmdList("Graphics Command List", QueueType_Graphics);

    Scratch->At = ScratchMark;
}

