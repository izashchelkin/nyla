static void
VulkanBufferEnsureHostWritesVisible(VkCommandBuffer Cmd, rhi_buffer_data* Buffer)
{
    if ((Buffer->MemoryUsage == MemoryUsage_CpuToGpu || Buffer->MemoryUsage == MemoryUsage_CpuToGpuCached) &&
        Buffer->Flags & VulkanFlag_Dirty) {
        VkBufferMemoryBarrier2 Barrier{};
        Barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
        Barrier.srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        Barrier.srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
        Barrier.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        Barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        Barrier.buffer = Buffer->Buffer;
        Barrier.offset = Buffer->DirtyBegin;
        Barrier.size = Buffer->DirtyEnd - Buffer->DirtyBegin;

        VkDependencyInfo DependencyInfo{};
        DependencyInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        DependencyInfo.bufferMemoryBarrierCount = 1;
        DependencyInfo.pBufferMemoryBarriers = &Barrier;

        vkCmdPipelineBarrier2(Cmd, &DependencyInfo);

        Buffer->Flags &= ~VulkanFlag_Dirty;
    }
}

struct vulkan_buffer_sync_state_info
{
    VkPipelineStageFlags2 Stage;
    VkAccessFlags2        Access;
};

static vulkan_buffer_sync_state_info
VulkanBufferStateGetSyncInfo(rhi_buffer_state State)
{
    vulkan_buffer_sync_state_info Ret{};

    switch (State) {
    case BufferState_Undefined: {
        Ret.Stage = VK_PIPELINE_STAGE_2_NONE;
        Ret.Access = VK_ACCESS_2_NONE;
    } break;

    case BufferState_CopySrc: {
        Ret.Stage = VK_PIPELINE_STAGE_2_COPY_BIT;
        Ret.Access = VK_ACCESS_2_TRANSFER_READ_BIT;
    } break;

    case BufferState_CopyDst: {
        Ret.Stage = VK_PIPELINE_STAGE_2_COPY_BIT;
        Ret.Access = VK_ACCESS_2_TRANSFER_WRITE_BIT;;
    } break;

    case BufferState_ShaderRead: {
        Ret.Stage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;

        Ret.Access = VK_ACCESS_2_UNIFORM_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
    } break;

    case BufferState_ShaderWrite: {
        Ret.Stage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;

        Ret.Access = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    } break;

    case BufferState_Vertex: {
        Ret.Stage = VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT;
        Ret.Access = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT;
    } break;

    case BufferState_Index: {
        Ret.Stage = VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT;
        Ret.Access = VK_ACCESS_2_INDEX_READ_BIT;
    } break;

    case BufferState_Indirect: {
        Ret.Stage = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
        Ret.Access = VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT;
    } break;

    case BufferState_AccelerationStructureInput: {
        Ret.Stage = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
        Ret.Access = VK_ACCESS_2_SHADER_READ_BIT;
    } break;

    case BufferState_AccelerationStructure: {
        Ret.Stage = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        Ret.Access = VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    } break;

    case BufferState_AccelerationStructureScratch: {
        Ret.Stage = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
        Ret.Access = VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    } break;

    default: {
        DASSERT(false);
    } break;
    }

    return Ret;
}

static VkBufferUsageFlags
ConvertBufferUsageIntoVkBufferUsageFlags(rhi_buffer_usage Usage)
{
    VkBufferUsageFlags Ret = 0;

    if (Usage & BufferUsage_Vertex) {
        Ret |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    }

    if (Usage & BufferUsage_Index) {
        Ret |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    }

    if (Usage & BufferUsage_Uniform) {
        Ret |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    }

    if (Usage & BufferUsage_CopySrc) {
        Ret |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    }

    if (Usage & BufferUsage_CopyDst) {
        Ret |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    }

    if (Usage & BufferUsage_Storage)
        Ret |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;

    if (Usage & BufferUsage_AccelerationStructureInput)
        Ret |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;

    if (Usage & BufferUsage_AccelerationStructure)
        Ret |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR;

    if (Usage & BufferUsage_AccelerationStructureScratch)
        Ret |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;

    if (Usage & (BufferUsage_AccelerationStructureInput | BufferUsage_AccelerationStructure |
                 BufferUsage_AccelerationStructureScratch))
        Ret |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;

    return Ret;
}

static rhi_buffer
RhiCreateBuffer(const char* BufferName, uint64_t BufferSize, rhi_buffer_usage BufferUsage, rhi_memory_usage MemoryUsage)
{
    DASSERT(BufferSize && MemoryUsage != MemoryUsage_Unknown);
    DASSERT(!(BufferUsage &
              (BufferUsage_Storage | BufferUsage_AccelerationStructure | BufferUsage_AccelerationStructureScratch)) ||
            MemoryUsage == MemoryUsage_GpuOnly);

    rhi_buffer_data* Buffer = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.BuffersCount; ++i) {
        if (!(RhiState->Buffers[i].Flags & VulkanFlag_Used)) {
            Buffer = &RhiState->Buffers[i];
            break;
        }
    }

    DASSERT(Buffer, "vulkan buffer pool exhausted");

    memset(Buffer, 0, sizeof(*Buffer));
    Buffer->Flags = VulkanFlag_Used;
    Buffer->Size = BufferSize;
    MemChargeGpu(BufferSize);
    Buffer->MemoryUsage = MemoryUsage;
    Buffer->Usage = BufferUsage;

    VkBufferCreateInfo BufferCreateInfo{};
    BufferCreateInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    BufferCreateInfo.size = BufferSize;
    BufferCreateInfo.usage = ConvertBufferUsageIntoVkBufferUsageFlags(BufferUsage);
    BufferCreateInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VK_CHECK(vkCreateBuffer(RhiState->Dev, &BufferCreateInfo, RhiState->vkAlloc, &Buffer->Buffer));

    VkMemoryRequirements MemRequirements;
    vkGetBufferMemoryRequirements(RhiState->Dev, Buffer->Buffer, &MemRequirements);

    uint32_t MemoryTypeIndex =
        VulkanFindMemoryTypeIndex(MemRequirements, ConvertMemoryUsageIntoVkMemoryPropertyFlags(Buffer->MemoryUsage));

    VkMemoryAllocateInfo MemoryAllocInfo{};
    MemoryAllocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    MemoryAllocInfo.allocationSize = MemRequirements.size;
    MemoryAllocInfo.memoryTypeIndex = MemoryTypeIndex;

    VkMemoryAllocateFlagsInfo AddressAllocation{};
    AddressAllocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;

    if (BufferCreateInfo.usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) {
        DASSERT(RhiState->Capabilities.Flags & Capability_RayQuery);

        AddressAllocation.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
        MemoryAllocInfo.pNext = &AddressAllocation;
    }

    VK_CHECK(vkAllocateMemory(RhiState->Dev, &MemoryAllocInfo, RhiState->vkAlloc, &Buffer->Memory));
    VK_CHECK(vkBindBufferMemory(RhiState->Dev, Buffer->Buffer, Buffer->Memory, 0));

    if (BufferCreateInfo.usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) {
        VkBufferDeviceAddressInfo AddressInfo{};
        AddressInfo.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
        AddressInfo.buffer = Buffer->Buffer;
        Buffer->Address = RhiState->Procs.vkGetBufferDeviceAddress(RhiState->Dev, &AddressInfo);
    }

    VulkanNameHandle(VK_OBJECT_TYPE_BUFFER, (uint64_t)Buffer->Buffer, BufferName);

    return Buffer;
}

static void
RhiDestroyBuffer(rhi_buffer Buffer)
{
    if (Buffer->Mapped) {
        vkUnmapMemory(RhiState->Dev, Buffer->Memory);
    }

    vkDestroyBuffer(RhiState->Dev, Buffer->Buffer, RhiState->vkAlloc);
    vkFreeMemory(RhiState->Dev, Buffer->Memory, RhiState->vkAlloc);
    MemUnchargeGpu(Buffer->Size);

    memset(Buffer, 0, sizeof(*Buffer));
}

static uint64_t
RhiGetBufferSize(rhi_buffer Buffer)
{
    return Buffer->Size;
}

static uint8_t*
RhiMapBuffer(rhi_buffer Buffer)
{
    DASSERT(Buffer->MemoryUsage != MemoryUsage_GpuOnly, "GPU-only buffer cannot be mapped");

    if (!Buffer->Mapped) {
        VK_CHECK(vkMapMemory(RhiState->Dev, Buffer->Memory, 0, VK_WHOLE_SIZE, 0, (void**)&Buffer->Mapped));
    }

    return Buffer->Mapped;
}

static void
RhiUnmapBuffer(rhi_buffer Buffer)
{
    if (Buffer->Mapped) {
        vkUnmapMemory(RhiState->Dev, Buffer->Memory);
        Buffer->Mapped = nullptr;
    }
}

static void
RhiCmdTransitionBuffer(rhi_cmdlist Cmd, rhi_buffer Buffer, rhi_buffer_state NewState)
{
    VkCommandBuffer Cmdbuf = Cmd->Cmdbuf;
    DASSERT(!Cmd->InPass, "buffer transitions must be outside a render pass");

    vulkan_buffer_sync_state_info OldSync = VulkanBufferStateGetSyncInfo(Buffer->State);
    vulkan_buffer_sync_state_info NewSync = VulkanBufferStateGetSyncInfo(NewState);

    VkBufferMemoryBarrier2 Barrier{};
    Barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
    Barrier.srcStageMask = OldSync.Stage;
    Barrier.srcAccessMask = OldSync.Access;
    Barrier.dstStageMask = NewSync.Stage;
    Barrier.dstAccessMask = NewSync.Access;
    Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    Barrier.buffer = Buffer->Buffer;
    Barrier.size = RhiGetBufferSize(Buffer);

    VkDependencyInfo DependencyInfo{};
    DependencyInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    DependencyInfo.bufferMemoryBarrierCount = 1;
    DependencyInfo.pBufferMemoryBarriers = &Barrier;

    vkCmdPipelineBarrier2(Cmdbuf, &DependencyInfo);

    Buffer->State = NewState;
}

static void
RhiCmdCopyBuffer(rhi_cmdlist Cmd, rhi_buffer Dst, uint32_t DstOffset, rhi_buffer Src, uint32_t SrcOffset, uint32_t Size)
{
    VkCommandBuffer Cmdbuf = Cmd->Cmdbuf;

    DASSERT(!Cmd->InPass, "buffer copies must be outside a render pass");
    DASSERT((uint64_t)SrcOffset + Size <= Src->Size && (uint64_t)DstOffset + Size <= Dst->Size,
            "buffer copy exceeds resource bounds");

    RhiCmdTransitionBuffer(Cmd, Dst, BufferState_CopyDst);
    RhiCmdTransitionBuffer(Cmd, Src, BufferState_CopySrc);
    VulkanBufferEnsureHostWritesVisible(Cmdbuf, Src);

    VkBufferCopy Region{};
    Region.srcOffset = SrcOffset;
    Region.dstOffset = DstOffset;
    Region.size = Size;

    vkCmdCopyBuffer(Cmdbuf, Src->Buffer, Dst->Buffer, 1, &Region);

    if (Dst->MemoryUsage == MemoryUsage_GpuToCpu) {
        VkBufferMemoryBarrier2 Barrier{};
        Barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
        Barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        Barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        Barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        Barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        Barrier.buffer = Dst->Buffer;
        Barrier.offset = DstOffset;
        Barrier.size = Size;

        VkDependencyInfo Dependency{};
        Dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        Dependency.bufferMemoryBarrierCount = 1;
        Dependency.pBufferMemoryBarriers = &Barrier;
        vkCmdPipelineBarrier2(Cmdbuf, &Dependency);
    }
}

static void
RhiCmdUavBarrierBuffer(rhi_cmdlist Cmd, rhi_buffer Buffer)
{
    VkCommandBuffer Cmdbuf = Cmd->Cmdbuf;
    DASSERT(!Cmd->InPass, "Vulkan buffer UAV barriers must be outside a render pass");

    VkBufferMemoryBarrier2 Barrier{};
    Barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
    Barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    Barrier.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
    Barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    Barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
    Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    Barrier.buffer = Buffer->Buffer;
    Barrier.offset = 0;
    Barrier.size = VK_WHOLE_SIZE;

    VkDependencyInfo DependencyInfo{};
    DependencyInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    DependencyInfo.bufferMemoryBarrierCount = 1;
    DependencyInfo.pBufferMemoryBarriers = &Barrier;

    vkCmdPipelineBarrier2(Cmdbuf, &DependencyInfo);
}

static void
RhiBufferMarkWritten(rhi_buffer Buffer, uint32_t Offset, uint32_t Size)
{
    if (Buffer->Flags & VulkanFlag_Dirty) {
        Buffer->DirtyBegin = MIN(Buffer->DirtyBegin, Offset);
        Buffer->DirtyEnd = MAX(Buffer->DirtyEnd, Offset + Size);
    } else {
        Buffer->Flags |= VulkanFlag_Dirty;
        Buffer->DirtyBegin = Offset;
        Buffer->DirtyEnd = Offset + Size;
    }
}
