#define GPU_TIMESTAMP_COUNT 2

static void
VulkanBeginGpuTiming(VkCommandBuffer Cmdbuf)
{
    if (!RhiState->GpuTimestamps)
        return;

    RhiState->Procs.vkCmdResetQueryPool(Cmdbuf, RhiState->GpuTimestamps, 0, GPU_TIMESTAMP_COUNT);
    RhiState->Procs.vkCmdWriteTimestamp(Cmdbuf, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, RhiState->GpuTimestamps, 0);
}

static void
VulkanEndGpuTiming(VkCommandBuffer Cmdbuf)
{
    if (!RhiState->GpuTimestamps)
        return;

    RhiState->Procs.vkCmdWriteTimestamp(Cmdbuf, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, RhiState->GpuTimestamps, 1);
    RhiState->GpuTimingPending = true;
}

static void
VulkanReadGpuTiming()
{
    if (!RhiState->GpuTimingPending)
        return;

    RhiState->GpuTimingPending = false;

    uint64_t Stamps[GPU_TIMESTAMP_COUNT];
    VkResult Result = RhiState->Procs.vkGetQueryPoolResults(RhiState->Dev, RhiState->GpuTimestamps, 0, GPU_TIMESTAMP_COUNT,
                                                            sizeof(Stamps), Stamps, sizeof(Stamps[0]),
                                                            VK_QUERY_RESULT_64_BIT);
    if (Result != VK_SUCCESS)
        return;

    uint64_t Mask = RhiState->GpuTimestampBits >= 64 ? ~0ull : (1ull << RhiState->GpuTimestampBits) - 1;
    uint64_t Ticks = (Stamps[1] - Stamps[0]) & Mask;
    RhiState->Timing.GpuFrameNs = (uint64_t)((double)Ticks * RhiState->PhysDevProps.limits.timestampPeriod);
}

static void
VulkanDestroyTextureCopyBuffers(rhi_cmdlist Cmd)
{
    while (Cmd->TextureCopyBuffers) {
        rhi_buffer Buffer = Cmd->TextureCopyBuffers;
        Cmd->TextureCopyBuffers = Buffer->NextTextureCopy;
        RhiDestroyBuffer(Buffer);
    }
}

static rhi_cmdlist
RhiCreateCmdList(const char* Name, rhi_queue_type QueueType)
{
    VkCommandPool CmdPool = GetDeviceQueue(QueueType)->CmdPool;

    VkCommandBufferAllocateInfo AllocInfo{};
    AllocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    AllocInfo.commandPool = CmdPool;
    AllocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    AllocInfo.commandBufferCount = 1;

    VkCommandBuffer CommandBuffer;
    VK_CHECK(vkAllocateCommandBuffers(RhiState->Dev, &AllocInfo, &CommandBuffer));

    rhi_cmdlist_data* Cmd = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.CmdListsCount; ++i) {
        if (!(RhiState->CmdLists[i].Flags & VulkanFlag_Used)) {
            Cmd = &RhiState->CmdLists[i];
            break;
        }
    }

    DASSERT(Cmd, "vulkan command list pool exhausted");

    memset(Cmd, 0, sizeof(*Cmd));
    Cmd->Flags = VulkanFlag_Used;
    Cmd->Cmdbuf = CommandBuffer;
    Cmd->QueueType = QueueType;

    VkDescriptorPoolSize Sizes[] = {
        VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, RhiState->Limits.MaxDrawCount},
        VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, RHI_MAX_COMPUTE_BUFFERS * RhiState->Limits.MaxDrawCount},
        VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, RhiState->Limits.MaxDrawCount}};

    VkDescriptorPoolCreateInfo Pool{};
    Pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    Pool.maxSets = 3 * RhiState->Limits.MaxDrawCount;
    Pool.poolSizeCount = (RhiState->Capabilities.Flags & Capability_RayQuery) ? 3 : 2;
    Pool.pPoolSizes = Sizes;
    VK_CHECK(vkCreateDescriptorPool(RhiState->Dev, &Pool, RhiState->vkAlloc, &Cmd->ComputeDescriptorPool));

    VulkanNameHandle(VK_OBJECT_TYPE_COMMAND_BUFFER, (uint64_t)Cmd->Cmdbuf, Name);

    return Cmd;
}

static void
RhiResetCmdList(rhi_cmdlist Cmd)
{
    VkCommandBuffer Cmdbuf = Cmd->Cmdbuf;

    VulkanDestroyTextureCopyBuffers(Cmd);
    VK_CHECK(vkResetCommandBuffer(Cmdbuf, 0));

    Cmd->InPass = false;
    Cmd->BoundGraphicsPipeline = nullptr;
    Cmd->BoundComputePipeline = nullptr;
    Cmd->ComputeAccelerationStructure = nullptr;
    memset(Cmd->ComputeBuffers, 0, sizeof(Cmd->ComputeBuffers));
    memset(Cmd->ComputeOffsets, 0, sizeof(Cmd->ComputeOffsets));
    Cmd->DispatchCount = 0;
    VK_CHECK(RhiState->Procs.vkResetDescriptorPool(RhiState->Dev, Cmd->ComputeDescriptorPool, 0));
    Cmd->FrameConstantHead = 0;
    Cmd->PassConstantHead = CbvOffset(RhiState->Limits.FrameConstantSize);
    Cmd->DrawConstantHead =
        Cmd->PassConstantHead + (RhiState->Limits.MaxPassCount * CbvOffset(RhiState->Limits.PassConstantSize));
}

static void
RhiDestroyCmdList(rhi_cmdlist Cmd)
{
    VulkanDestroyTextureCopyBuffers(Cmd);
    RhiState->Procs.vkDestroyDescriptorPool(RhiState->Dev, Cmd->ComputeDescriptorPool, RhiState->vkAlloc);

    VkCommandPool CmdPool = GetDeviceQueue(Cmd->QueueType)->CmdPool;
    vkFreeCommandBuffers(RhiState->Dev, CmdPool, 1, &Cmd->Cmdbuf);
    *Cmd = rhi_cmdlist_data{};
}
