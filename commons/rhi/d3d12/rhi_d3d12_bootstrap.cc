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
    SrvRange.NumDescriptors = rhi->Limits.SampledTextureViewsCount;
    SrvRange.BaseShaderRegister = 0;
    SrvRange.RegisterSpace = 1;
    SrvRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    Parameters[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    Parameters[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    Parameters[3].DescriptorTable.NumDescriptorRanges = 1;
    Parameters[3].DescriptorTable.pDescriptorRanges = &SrvRange;

    D3D12_DESCRIPTOR_RANGE SamplerRange{};
    SamplerRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
    SamplerRange.NumDescriptors = rhi->Limits.SamplersCount;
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

    D3D12_CHECK(rhi->Dev->CreateRootSignature(0, Signature->GetBufferPointer(), Signature->GetBufferSize(),
                                              IID_ID3D12RootSignature, (void**)&rhi->RootSignature));

    Signature->Release();
}

static void
RhiBootstrap(alloc* Scratch, rhi_init_desc* Config)
{
    DASSERT(!rhi && Config);

    uint8_t* ScratchMark = Scratch->At;

    rhi = PUSH_ALLOC(&PermanentAlloc, rhi_state, 1);
    memset(rhi, 0, sizeof(*rhi));
    rhi->ClearColor[3] = 1.0f;
    rhi->Limits = Config->Limits;
    rhi->PreserveOutput = Config->PreserveOutput;

    rhi->CmdLists = PUSH_ALLOC(&PermanentAlloc, rhi_cmdlist_data, rhi->Limits.CmdListsCount);
    rhi->Buffers = PUSH_ALLOC(&PermanentAlloc, rhi_buffer_data, rhi->Limits.BuffersCount);
    rhi->Textures = PUSH_ALLOC(&PermanentAlloc, rhi_texture_data, rhi->Limits.TexturesCount);
    rhi->Heaps = PUSH_ALLOC(&PermanentAlloc, rhi_heap_data, rhi->Limits.HeapsCount);
    rhi->SampledTextureViews = PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, rhi->Limits.SampledTextureViewsCount);
    rhi->RenderTargetViews =
        PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, rhi->Limits.RenderTargetViewsCount + 16);

    rhi->DepthStencilViews = PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, rhi->Limits.DepthStencilViewsCount);
    rhi->Samplers = PUSH_ALLOC(&PermanentAlloc, rhi_sampler_data, rhi->Limits.SamplersCount);
    rhi->Shaders = PUSH_ALLOC(&PermanentAlloc, rhi_shader_data, rhi->Limits.ShadersCount);
    rhi->GraphicsPipelines =
        PUSH_ALLOC(&PermanentAlloc, rhi_graphics_pipeline_data, rhi->Limits.GraphicsPipelinesCount);

    rhi->ComputePipelines = PUSH_ALLOC(&PermanentAlloc, rhi_compute_pipeline_data, rhi->Limits.ComputePipelinesCount);
    rhi->AccelerationStructures =
        PUSH_ALLOC(&PermanentAlloc, rhi_acceleration_structure_data, rhi->Limits.AccelerationStructuresCount);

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

    D3D12_CHECK(CreateDXGIFactory2(0, IID_IDXGIFactory4, (void**)&rhi->Factory));

    IDXGIAdapter1* Adapter = nullptr;

    for (uint32_t DisplayOnly = 2; DisplayOnly-- && !Adapter;) {
        for (UINT i = 0;; ++i) {
            IDXGIAdapter1* Candidate = nullptr;
            if (rhi->Factory->EnumAdapters1(i, &Candidate) == DXGI_ERROR_NOT_FOUND)
                break;

            DXGI_ADAPTER_DESC1 AdapterDesc{};
            Candidate->GetDesc1(&AdapterDesc);

            if (AdapterDesc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
                Candidate->Release();
                continue;
            }

            if (DisplayOnly) {
                IDXGIOutput* Output = nullptr;
                if (FAILED(Candidate->EnumOutputs(0, &Output))) {
                    Candidate->Release();
                    continue;
                }

                Output->Release();
            }

            if (SUCCEEDED(
                    D3D12CreateDevice(Candidate, D3D_FEATURE_LEVEL_11_0, IID_ID3D12Device, (void**)&rhi->Dev))) {
                Adapter = Candidate;
                DLOG("Picked D3D12 device: %ls", AdapterDesc.Description);
                break;
            }

            Candidate->Release();
        }
    }

    ASSERT_ALWAYS(rhi->Dev, "no capable D3D12 adapter found");

    rhi->Capabilities.Flags |= Capability_Compute;

    D3D12_FEATURE_DATA_D3D12_OPTIONS5 Raytracing{};
    D3D12_FEATURE_DATA_SHADER_MODEL ShaderModel{};
    ShaderModel.HighestShaderModel = D3D_SHADER_MODEL_6_5;
    if (Config->EnableRayTracing && DeviceGetGraphicsLimits().RayQuery &&
        SUCCEEDED(rhi->Dev->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &Raytracing, sizeof(Raytracing))) &&
        Raytracing.RaytracingTier >= D3D12_RAYTRACING_TIER_1_1 &&
        SUCCEEDED(rhi->Dev->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &ShaderModel, sizeof(ShaderModel))) &&
        ShaderModel.HighestShaderModel >= D3D_SHADER_MODEL_6_5 &&
        SUCCEEDED(rhi->Dev->QueryInterface(IID_ID3D12Device5, (void**)&rhi->RaytracingDevice)))
        rhi->Capabilities.Flags |= Capability_RayQuery;

    D3D12CreateComputeRootSignature();

    if (Adapter)
        Adapter->Release();

    {
        D3D12_COMMAND_QUEUE_DESC QueueDesc{};
        QueueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        QueueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        D3D12_CHECK(
            rhi->Dev->CreateCommandQueue(&QueueDesc, IID_ID3D12CommandQueue, (void**)&rhi->GraphicsQueue.Queue));

        rhi->GraphicsQueue.Type = QueueType_Graphics;
        rhi->GraphicsQueue.FenceValue = 0;
        rhi->GraphicsQueue.FenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        D3D12_CHECK(
            rhi->Dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_ID3D12Fence, (void**)&rhi->GraphicsQueue.Fence));
    }

    uint64_t TimestampFrequency = 0;
    if (SUCCEEDED(rhi->GraphicsQueue.Queue->GetTimestampFrequency(&TimestampFrequency)) && TimestampFrequency) {
        D3D12_QUERY_HEAP_DESC HeapDesc{};
        HeapDesc.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
        HeapDesc.Count = GPU_TIMESTAMP_COUNT;
        D3D12_CHECK(rhi->Dev->CreateQueryHeap(&HeapDesc, IID_ID3D12QueryHeap, (void**)&rhi->GpuTimestamps));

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

        D3D12_CHECK(rhi->Dev->CreateCommittedResource(&HeapProps, D3D12_HEAP_FLAG_NONE, &Desc,
                                                      D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_ID3D12Resource,
                                                      (void**)&rhi->GpuTimestampReadback));

        D3D12NameObject(rhi->GpuTimestamps, "GPU frame timestamps");
        D3D12NameObject(rhi->GpuTimestampReadback, "GPU frame timestamps readback");
        rhi->GpuTimestampFrequency = TimestampFrequency;
    }

    {
        D3D12_DESCRIPTOR_HEAP_DESC RtvDesc{};
        RtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        RtvDesc.NumDescriptors = rhi->Limits.RenderTargetViewsCount + 16;
        D3D12_CHECK(rhi->Dev->CreateDescriptorHeap(&RtvDesc, IID_ID3D12DescriptorHeap, (void**)&rhi->RtvHeap));
        rhi->RtvDescriptorSize = rhi->Dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

        D3D12_DESCRIPTOR_HEAP_DESC DsvDesc{};
        DsvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
        DsvDesc.NumDescriptors = rhi->Limits.DepthStencilViewsCount;
        D3D12_CHECK(rhi->Dev->CreateDescriptorHeap(&DsvDesc, IID_ID3D12DescriptorHeap, (void**)&rhi->DsvHeap));
        rhi->DsvDescriptorSize = rhi->Dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);

        D3D12_DESCRIPTOR_HEAP_DESC SrvDesc{};
        SrvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        SrvDesc.NumDescriptors = rhi->Limits.SampledTextureViewsCount;
        SrvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        D3D12_CHECK(rhi->Dev->CreateDescriptorHeap(&SrvDesc, IID_ID3D12DescriptorHeap, (void**)&rhi->SrvHeap));
        rhi->SrvDescriptorSize = rhi->Dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

        D3D12_DESCRIPTOR_HEAP_DESC SamplerDesc{};
        SamplerDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER;
        SamplerDesc.NumDescriptors = rhi->Limits.SamplersCount;
        SamplerDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        D3D12_CHECK(rhi->Dev->CreateDescriptorHeap(&SamplerDesc, IID_ID3D12DescriptorHeap, (void**)&rhi->SamplerHeap));
        rhi->SamplerDescriptorSize = rhi->Dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
    }

    CreateRootSignature();

    {
        uint64_t BufferSize = 0;
        BufferSize += CbvOffset(rhi->Limits.FrameConstantSize);
        BufferSize += rhi->Limits.MaxPassCount * CbvOffset(rhi->Limits.PassConstantSize);
        BufferSize += rhi->Limits.MaxDrawCount * CbvOffset(rhi->Limits.DrawConstantSize);

        DLOG("Constants Buffer Size: %" PRIu64 "kb", CEIL_DIV(BufferSize, 1 << 10));

        rhi->ConstantsBuffer = RhiCreateBuffer("Draw Constants", BufferSize, BufferUsage_Uniform, MemoryUsage_CpuToGpu);
    }

    rhi->GraphicsQueue.Cmd = RhiCreateCmdList("Graphics Command List", QueueType_Graphics);

    Scratch->At = ScratchMark;
}

