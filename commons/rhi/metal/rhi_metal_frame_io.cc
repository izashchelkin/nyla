static void
MetalReadGpuTiming(rhi_cmdlist Cmd)
{
    if (!Cmd->CommandBuffer || Cmd->CommandBuffer.status != MTLCommandBufferStatusCompleted)
        return;

    CFTimeInterval Start = Cmd->CommandBuffer.GPUStartTime;
    CFTimeInterval End = Cmd->CommandBuffer.GPUEndTime;
    if (End > Start)
        RhiTiming.GpuFrameNs = (uint64_t)((End - Start) * 1e9);
}

static rhi_cmdlist
RhiFrameBegin(alloc* Scratch)
{
    DASSERT(!(rhi->Flags & State_FrameRecording), "frame already recording");

    RhiWaitCmdList(rhi->GraphicsQueue.Cmd);
    MetalReadGpuTiming(rhi->GraphicsQueue.Cmd);
    MetalFrameRecycle();
    RhiResetCmdList(rhi->GraphicsQueue.Cmd);
    rhi->Flags |= State_FrameRecording;
    MetalFrameAcquire();

    return rhi->GraphicsQueue.Cmd;
}

static void
RhiFrameEnd(alloc* Scratch)
{
    rhi_cmdlist Cmd = rhi->GraphicsQueue.Cmd;
    DASSERT(Cmd->CommandBuffer && !Cmd->Pass && !Cmd->Render);

#ifndef NDEBUG
    MTLCommandBufferStatus Status = Cmd->CommandBuffer.status;
    DASSERT(Status == MTLCommandBufferStatusNotEnqueued);
#endif

    MetalEndBlit(Cmd);
    WriteDescriptorTables(Scratch);
    MetalFramePresent(Cmd);
    [Cmd->CommandBuffer commit];
    rhi->Flags &= ~State_FrameRecording;
    RhiFrameSubmitted();
}

static void
RhiSampleVsync(uint64_t MaxAgeUs)
{
}
