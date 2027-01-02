static rhi_cmdlist
RhiFrameBegin(alloc* Scratch)
{
    uint8_t* ScratchMark = Scratch->At;
    DASSERT(!(RhiState->Flags & State_FrameRecording), "frame already recording");

    RhiWaitCmdList(RhiState->GraphicsQueue.Cmd);
    D3D12ReadGpuTiming();
    D3D12FrameAcquire(Scratch);

    rhi_cmdlist Cmd = RhiState->GraphicsQueue.Cmd;
    RhiResetCmdList(Cmd);
    RhiState->Flags |= State_FrameRecording;

    Cmd->List->SetGraphicsRootSignature(RhiState->RootSignature);
    Cmd->List->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    D3D12BeginGpuTiming(Cmd);
    ++RhiState->FrameMarkerIndex;

    Scratch->At = ScratchMark;

    return RhiState->GraphicsQueue.Cmd;
}

static void
RhiFrameEnd(alloc* Scratch)
{
    uint8_t* ScratchMark = Scratch->At;
    DASSERT((RhiState->Flags & State_FrameRecording) && !RhiState->GraphicsQueue.Cmd->InPass,
            "frame end requires completed render passes");

    rhi_cmdlist_data* Cmd = RhiState->GraphicsQueue.Cmd;

    D3D12EndGpuTiming(Cmd);

    D3D12_CHECK(Cmd->List->Close());

    WriteDescriptorTables(Scratch);

    ID3D12CommandList* Lists[1] = {Cmd->List};
    RhiState->GraphicsQueue.Queue->ExecuteCommandLists(1, Lists);

    Cmd->CompletionValue = D3D12SubmitSignal(&RhiState->GraphicsQueue);
    RhiState->Flags &= ~State_FrameRecording;
    D3D12FramePresent();
    RhiFrameSubmitted();

    Scratch->At = ScratchMark;
}

static void
RhiSampleVsync(uint64_t MaxAgeUs)
{
}
