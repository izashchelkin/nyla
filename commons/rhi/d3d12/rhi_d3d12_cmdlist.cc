#define GPU_TIMESTAMP_COUNT 2

static void
D3D12BeginGpuTiming(rhi_cmdlist_data* Cmd)
{
    if (!rhi->GpuTimestamps)
        return;

    Cmd->List->EndQuery(rhi->GpuTimestamps, D3D12_QUERY_TYPE_TIMESTAMP, 0);
}

static void
D3D12EndGpuTiming(rhi_cmdlist_data* Cmd)
{
    if (!rhi->GpuTimestamps)
        return;

    Cmd->List->EndQuery(rhi->GpuTimestamps, D3D12_QUERY_TYPE_TIMESTAMP, 1);
    Cmd->List->ResolveQueryData(rhi->GpuTimestamps, D3D12_QUERY_TYPE_TIMESTAMP, 0, GPU_TIMESTAMP_COUNT,
                                rhi->GpuTimestampReadback, 0);
    rhi->GpuTimingPending = true;
}

static void
D3D12ReadGpuTiming()
{
    if (!rhi->GpuTimingPending)
        return;

    rhi->GpuTimingPending = false;

    void* Data = nullptr;
    D3D12_RANGE Range{0, GPU_TIMESTAMP_COUNT * sizeof(uint64_t)};
    if (FAILED(rhi->GpuTimestampReadback->Map(0, &Range, &Data)))
        return;

    uint64_t Stamps[GPU_TIMESTAMP_COUNT];
    memcpy(Stamps, Data, sizeof(Stamps));

    D3D12_RANGE Written{0, 0};
    rhi->GpuTimestampReadback->Unmap(0, &Written);
    if (Stamps[1] < Stamps[0])
        return;

    RhiTiming.GpuFrameNs = (Stamps[1] - Stamps[0]) * 1'000'000'000ull / rhi->GpuTimestampFrequency;
}

static rhi_cmdlist
RhiCreateCmdList(const char* Name, rhi_queue_type QueueType)
{
    rhi_cmdlist_data* Cmd = nullptr;

    for (uint32_t i = 0; i < rhi->Limits.CmdListsCount; ++i) {
        if (!(rhi->CmdLists[i].Flags & D3D12Flag_Used)) {
            Cmd = &rhi->CmdLists[i];
            break;
        }
    }

    DASSERT(Cmd, "d3d12 command list pool exhausted");

    memset(Cmd, 0, sizeof(*Cmd));
    Cmd->Flags = D3D12Flag_Used;
    Cmd->QueueType = QueueType;

    D3D12_CHECK(rhi->Dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_ID3D12CommandAllocator,
                                                 (void**)&Cmd->Allocator));

    D3D12_CHECK(rhi->Dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, Cmd->Allocator, nullptr,
                                            IID_ID3D12GraphicsCommandList, (void**)&Cmd->List));

    Cmd->List->Close();

    if (rhi->Capabilities.Flags & Capability_RayQuery)
        D3D12_CHECK(Cmd->List->QueryInterface(IID_ID3D12GraphicsCommandList4, (void**)&Cmd->RaytracingList));

    D3D12NameObject(Cmd->Allocator, Name);
    D3D12NameObject(Cmd->List, Name);

    return Cmd;
}

static void
RhiResetCmdList(rhi_cmdlist Cmd)
{
    while (Cmd->BuildBuffers) {
        rhi_buffer Buffer = Cmd->BuildBuffers;
        Cmd->BuildBuffers = Buffer->NextBuild;
        RhiDestroyBuffer(Buffer);
    }

    D3D12_CHECK(Cmd->Allocator->Reset());
    D3D12_CHECK(Cmd->List->Reset(Cmd->Allocator, nullptr));

    Cmd->BoundGraphicsPipeline = nullptr;
    Cmd->BoundComputePipeline = nullptr;
    memset(Cmd->ComputeBuffers, 0, sizeof(Cmd->ComputeBuffers));
    memset(Cmd->ComputeOffsets, 0, sizeof(Cmd->ComputeOffsets));
    Cmd->ComputeAccelerationStructure = nullptr;
    memset(Cmd->VertexViews, 0, sizeof(Cmd->VertexViews));
    Cmd->VertexBindingMask = 0;
    Cmd->InPass = false;
    Cmd->FrameConstantHead = 0;
    Cmd->PassConstantHead = CbvOffset(rhi->Limits.FrameConstantSize);
    Cmd->DrawConstantHead =
        Cmd->PassConstantHead + (rhi->Limits.MaxPassCount * CbvOffset(rhi->Limits.PassConstantSize));

    ID3D12DescriptorHeap* Heaps[2] = {rhi->SrvHeap, rhi->SamplerHeap};
    Cmd->List->SetDescriptorHeaps(2, Heaps);
}

static void
RhiDestroyCmdList(rhi_cmdlist Cmd)
{
    while (Cmd->BuildBuffers) {
        rhi_buffer Buffer = Cmd->BuildBuffers;
        Cmd->BuildBuffers = Buffer->NextBuild;
        RhiDestroyBuffer(Buffer);
    }

    if (Cmd->RaytracingList)
        Cmd->RaytracingList->Release();

    if (Cmd->List)
        Cmd->List->Release();

    if (Cmd->Allocator)
        Cmd->Allocator->Release();

    memset(Cmd, 0, sizeof(*Cmd));
}
