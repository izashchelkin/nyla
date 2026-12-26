static rhi_cmdlist
RhiFrameBegin(alloc* Scratch)
{
    uint8_t* ScratchMark = Scratch->At;
    DASSERT(!(rhi->Flags & State_FrameRecording), "frame already recording");

    RhiWaitCmdList(rhi->GraphicsQueue.Cmd);
    D3D12ReadGpuTiming();
    D3D12FrameAcquire(Scratch);

    rhi_cmdlist Cmd = rhi->GraphicsQueue.Cmd;
    RhiResetCmdList(Cmd);
    rhi->Flags |= State_FrameRecording;

    Cmd->List->SetGraphicsRootSignature(rhi->RootSignature);
    Cmd->List->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    D3D12BeginGpuTiming(Cmd);
    ++rhi->FrameMarkerIndex;

    Scratch->At = ScratchMark;

    return rhi->GraphicsQueue.Cmd;
}

static void
RhiFrameEnd(alloc* Scratch)
{
    uint8_t* ScratchMark = Scratch->At;
    DASSERT((rhi->Flags & State_FrameRecording) && !rhi->GraphicsQueue.Cmd->InPass,
            "frame end requires completed render passes");

    rhi_cmdlist_data* Cmd = rhi->GraphicsQueue.Cmd;

    D3D12EndGpuTiming(Cmd);

    D3D12_CHECK(Cmd->List->Close());

    WriteDescriptorTables(Scratch);

    ID3D12CommandList* Lists[1] = {Cmd->List};
    rhi->GraphicsQueue.Queue->ExecuteCommandLists(1, Lists);

    Cmd->CompletionValue = D3D12SubmitSignal(&rhi->GraphicsQueue);
    rhi->Flags &= ~State_FrameRecording;
    D3D12FramePresent();
    RhiFrameSubmitted();

    Scratch->At = ScratchMark;
}

static void
RhiSampleVsync(uint64_t MaxAgeUs)
{
}
