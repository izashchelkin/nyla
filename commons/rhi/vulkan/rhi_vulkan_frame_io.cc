static rhi_cmdlist
RhiFrameBegin(alloc* Scratch)
{
    uint8_t* ScratchMark = Scratch->At;
    DASSERT(!(rhi->Flags & State_FrameRecording), "frame already recording");

    RhiWaitCmdList(rhi->GraphicsQueue.Cmd);
    VulkanReadGpuTiming();
    VulkanFrameAcquire();

    rhi_cmdlist Cmd = rhi->GraphicsQueue.Cmd;
    RhiResetCmdList(Cmd);
    rhi->Flags |= State_FrameRecording;

    VkCommandBuffer Cmdbuf = Cmd->Cmdbuf;

    VkCommandBufferBeginInfo CommandBufferBeginInfo{};
    CommandBufferBeginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;

    VK_CHECK(vkBeginCommandBuffer(Cmdbuf, &CommandBufferBeginInfo));
    VulkanBeginGpuTiming(Cmdbuf);

    char Name[32];
    snprintf(Name, sizeof(Name), "Frame %llu", (unsigned long long)rhi->FrameMarkerIndex++);
    RhiCmdBeginMarker(Cmd, Name);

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
    VkCommandBuffer Cmdbuf = Cmd->Cmdbuf;

    RhiCmdEndMarker(Cmd);
    VulkanEndGpuTiming(Cmdbuf);

    VK_CHECK(vkEndCommandBuffer(Cmdbuf));

    WriteDescriptorTables(Scratch);

    rhi->GraphicsQueue.CmdDone = rhi->GraphicsQueue.TimelineNext++;
    Cmd->CompletionValue = rhi->GraphicsQueue.CmdDone;

    VkTimelineSemaphoreSubmitInfo TimelineSubmitInfo{};
    TimelineSubmitInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO;
    TimelineSubmitInfo.signalSemaphoreValueCount = 1;
    TimelineSubmitInfo.pSignalSemaphoreValues = &rhi->GraphicsQueue.CmdDone;

    VkSubmitInfo SubmitInfo{};
    SubmitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    SubmitInfo.pNext = &TimelineSubmitInfo;
    SubmitInfo.commandBufferCount = 1;
    SubmitInfo.pCommandBuffers = &Cmdbuf;
    SubmitInfo.signalSemaphoreCount = 1;
    SubmitInfo.pSignalSemaphores = &rhi->GraphicsQueue.Timeline;

    VK_CHECK(vkQueueSubmit(rhi->GraphicsQueue.Queue, 1, &SubmitInfo, VK_NULL_HANDLE));
    rhi->Flags &= ~State_FrameRecording;
    VulkanFramePresent();
    RhiFrameSubmitted();

    Scratch->At = ScratchMark;
}

static void
RhiSampleVsync(uint64_t MaxAgeUs)
{
}
