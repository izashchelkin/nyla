static rhi_cmdlist
RhiFrameBegin(alloc* Scratch)
{
    uint8_t* ScratchMark = Scratch->At;
    DASSERT(!(RhiState->Flags & State_FrameRecording), "frame already recording");

    RhiWaitCmdList(RhiState->GraphicsQueue.Cmd);
    VulkanReadGpuTiming();
    VulkanFrameAcquire();

    rhi_cmdlist Cmd = RhiState->GraphicsQueue.Cmd;
    RhiResetCmdList(Cmd);
    RhiState->Flags |= State_FrameRecording;

    VkCommandBuffer Cmdbuf = Cmd->Cmdbuf;

    VkCommandBufferBeginInfo CommandBufferBeginInfo{};
    CommandBufferBeginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;

    VK_CHECK(vkBeginCommandBuffer(Cmdbuf, &CommandBufferBeginInfo));
    VulkanBeginGpuTiming(Cmdbuf);

    char Name[32];
    snprintf(Name, sizeof(Name), "Frame %llu", (unsigned long long)RhiState->FrameMarkerIndex++);
    RhiCmdBeginMarker(Cmd, Name);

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
    VkCommandBuffer Cmdbuf = Cmd->Cmdbuf;

    RhiCmdEndMarker(Cmd);
    VulkanEndGpuTiming(Cmdbuf);

    VK_CHECK(vkEndCommandBuffer(Cmdbuf));

    WriteDescriptorTables(Scratch);

    RhiState->GraphicsQueue.CmdDone = RhiState->GraphicsQueue.TimelineNext++;
    Cmd->CompletionValue = RhiState->GraphicsQueue.CmdDone;

    VkTimelineSemaphoreSubmitInfo TimelineSubmitInfo{};
    TimelineSubmitInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO;
    TimelineSubmitInfo.signalSemaphoreValueCount = 1;
    TimelineSubmitInfo.pSignalSemaphoreValues = &RhiState->GraphicsQueue.CmdDone;

    VkSubmitInfo SubmitInfo{};
    SubmitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    SubmitInfo.pNext = &TimelineSubmitInfo;
    SubmitInfo.commandBufferCount = 1;
    SubmitInfo.pCommandBuffers = &Cmdbuf;
    SubmitInfo.signalSemaphoreCount = 1;
    SubmitInfo.pSignalSemaphores = &RhiState->GraphicsQueue.Timeline;

    VK_CHECK(vkQueueSubmit(RhiState->GraphicsQueue.Queue, 1, &SubmitInfo, VK_NULL_HANDLE));
    RhiState->Flags &= ~State_FrameRecording;
    RhiState->Timing.QueuedAt = (RhiState->Flags & State_SwapchainUsable) ? GetMonoTimeMicros() : 0;
    VulkanFramePresent();
    RhiFrameSubmitted();

    Scratch->At = ScratchMark;
}

static void
RhiSampleVsync(uint64_t MaxAgeUs)
{
}
