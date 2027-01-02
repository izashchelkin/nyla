static void
MetalReadGpuTiming(rhi_cmdlist Cmd)
{
    if (!Cmd->CommandBuffer || Cmd->CommandBuffer.status != MTLCommandBufferStatusCompleted)
        return;

    CFTimeInterval Start = Cmd->CommandBuffer.GPUStartTime;
    CFTimeInterval End = Cmd->CommandBuffer.GPUEndTime;
    if (End > Start)
        RhiState->Timing.GpuFrameNs = (uint64_t)((End - Start) * 1e9);
}

static rhi_cmdlist
RhiFrameBegin(alloc* Scratch)
{
    DASSERT(!(RhiState->Flags & State_FrameRecording), "frame already recording");

    RhiWaitCmdList(RhiState->GraphicsQueue.Cmd);
    MetalReadGpuTiming(RhiState->GraphicsQueue.Cmd);
    MetalFrameRecycle();
    RhiResetCmdList(RhiState->GraphicsQueue.Cmd);
    RhiState->Flags |= State_FrameRecording;
    MetalFrameAcquire();

    return RhiState->GraphicsQueue.Cmd;
}

static void
RhiFrameEnd(alloc* Scratch)
{
    rhi_cmdlist Cmd = RhiState->GraphicsQueue.Cmd;
    DASSERT(Cmd->CommandBuffer && !Cmd->Pass && !Cmd->Render);

#ifndef NDEBUG
    MTLCommandBufferStatus Status = Cmd->CommandBuffer.status;
    DASSERT(Status == MTLCommandBufferStatusNotEnqueued);
#endif

    MetalEndBlit(Cmd);
    WriteDescriptorTables(Scratch);
    MetalFramePresent(Cmd);
    [Cmd->CommandBuffer commit];
    RhiState->Flags &= ~State_FrameRecording;
    RhiFrameSubmitted();
}

static void
RhiSampleVsync(uint64_t MaxAgeUs)
{
}
