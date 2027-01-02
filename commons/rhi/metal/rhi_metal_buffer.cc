static rhi_buffer
RhiCreateBuffer(const char* Name, uint64_t Size, rhi_buffer_usage Usage, rhi_memory_usage MemoryUsage)
{
    DASSERT(Size && MemoryUsage != MemoryUsage_Unknown);
    DASSERT(!(Usage &
              (BufferUsage_Storage | BufferUsage_AccelerationStructure | BufferUsage_AccelerationStructureScratch)) ||
            MemoryUsage == MemoryUsage_GpuOnly);

    rhi_buffer Buffer = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.BuffersCount; ++i) {
        if (!RhiState->Buffers[i].Buffer) {
            Buffer = &RhiState->Buffers[i];
            break;
        }
    }

    DASSERT(Buffer, "Metal buffer pool exhausted");

    MTLResourceOptions Options =
        MemoryUsage == MemoryUsage_GpuOnly ? MTLResourceStorageModePrivate : MTLResourceStorageModeShared;

    Options |= MTLResourceHazardTrackingModeUntracked;
    Buffer->Buffer = [RhiState->Dev newBufferWithLength:Size options:Options];
    MetalCheck(Buffer->Buffer, nil);
    Buffer->Size = Size;
    MemChargeGpu(Size);
    Buffer->MemoryUsage = MemoryUsage;
    Buffer->Usage = Usage;
#if RHI_NAMES
    Buffer->Buffer.label = MetalString(Name);
#endif
    return Buffer;
}

static void
RhiDestroyBuffer(rhi_buffer Buffer)
{
    [Buffer->Buffer release];
    MemUnchargeGpu(Buffer->Size);
    *Buffer = rhi_buffer_data{};
}

static uint64_t
RhiGetBufferSize(rhi_buffer Buffer)
{
    return Buffer->Size;
}

static uint8_t*
RhiMapBuffer(rhi_buffer Buffer)
{
    DASSERT(Buffer->MemoryUsage != MemoryUsage_GpuOnly, "private Metal buffer cannot be mapped");

    return (uint8_t*)[Buffer->Buffer contents];
}

static void
RhiUnmapBuffer(rhi_buffer Buffer)
{
}

static void
RhiBufferMarkWritten(rhi_buffer Buffer, uint32_t Offset, uint32_t Size)
{
    DASSERT(Buffer->MemoryUsage != MemoryUsage_GpuOnly);
    DASSERT((uint64_t)Offset + Size <= Buffer->Size);
}

static void
RhiCmdTransitionBuffer(rhi_cmdlist Cmd, rhi_buffer Buffer, rhi_buffer_state State)
{
    DASSERT(Cmd && Cmd->CommandBuffer && Buffer && Buffer->Buffer);

    if (Buffer->State != State)
        MetalEndRender(Cmd);

    if (Cmd->Blit && Buffer->BlitEncoder == Cmd->BlitEncoder &&
        (Buffer->State != BufferState_CopySrc || State != BufferState_CopySrc))
        MetalEndBlit(Cmd);

    Buffer->State = State;
}

static void
RhiCmdCopyBuffer(rhi_cmdlist Cmd, rhi_buffer Dst, uint32_t DstOffset, rhi_buffer Src, uint32_t SrcOffset, uint32_t Size)
{
    DASSERT(Cmd && Cmd->CommandBuffer);
    DASSERT(Dst && Src && Dst != Src && (Dst->Usage & BufferUsage_CopyDst) && (Src->Usage & BufferUsage_CopySrc),
            "buffer copy requires transfer usage");

    DASSERT((uint64_t)DstOffset + Size <= Dst->Size && (uint64_t)SrcOffset + Size <= Src->Size);

    RhiCmdTransitionBuffer(Cmd, Src, BufferState_CopySrc);
    RhiCmdTransitionBuffer(Cmd, Dst, BufferState_CopyDst);
    [MetalBlit(Cmd) copyFromBuffer:Src->Buffer
                      sourceOffset:SrcOffset
                          toBuffer:Dst->Buffer
                 destinationOffset:DstOffset
                              size:Size];

    Src->BlitEncoder = Cmd->BlitEncoder;
    Dst->BlitEncoder = Cmd->BlitEncoder;
}

static void
RhiCmdUavBarrierBuffer(rhi_cmdlist Cmd, rhi_buffer Buffer)
{
    DASSERT(Cmd->CommandBuffer);

    MetalEndRender(Cmd);
    MetalEndBlit(Cmd);
}
