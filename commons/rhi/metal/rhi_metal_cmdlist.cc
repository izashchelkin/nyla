static rhi_cmdlist
RhiCreateCmdList(const char* Name, rhi_queue_type QueueType)
{
    DASSERT(QueueType == QueueType_Graphics || QueueType == QueueType_Transfer);

    rhi_cmdlist Cmd = nullptr;

    for (uint32_t i = 0; i < rhi->Limits.CmdListsCount; ++i) {
        if (!(rhi->CmdLists[i].Flags & MetalFlag_Used)) {
            Cmd = &rhi->CmdLists[i];
            break;
        }
    }

    DASSERT(Cmd, "Metal command list pool exhausted");

    Cmd->Flags |= MetalFlag_Used;
    Cmd->Fence = [rhi->Dev newFence];
    MetalCheck(Cmd->Fence, nil);

    uint64_t Size = CbvOffset(rhi->Limits.FrameConstantSize) +
                    (uint64_t)rhi->Limits.MaxPassCount * CbvOffset(rhi->Limits.PassConstantSize) +
                    (uint64_t)rhi->Limits.MaxDrawCount * CbvOffset(rhi->Limits.DrawConstantSize);

    Cmd->Constants = RhiCreateBuffer(Name, Size, BufferUsage_Uniform, MemoryUsage_CpuToGpu);

    return Cmd;
}

static void
RhiResetCmdList(rhi_cmdlist Cmd)
{
    MetalWaitCmd(Cmd);

    while (Cmd->BuildBuffers) {
        rhi_buffer Buffer = Cmd->BuildBuffers;
        Cmd->BuildBuffers = Buffer->NextBuild;
        RhiDestroyBuffer(Buffer);
    }

    [Cmd->CommandBuffer release];

    MTLCommandBufferDescriptor* Desc = [MTLCommandBufferDescriptor new];
    Desc.retainedReferences = YES;
#if RHI_VALIDATIONS
    Desc.errorOptions = MTLCommandBufferErrorOptionEncoderExecutionStatus;
#endif
    Cmd->CommandBuffer = [[rhi->GraphicsQueue.Queue commandBufferWithDescriptor:Desc] retain];
    [Desc release];
    MetalCheck(Cmd->CommandBuffer, nil);
    Cmd->Render = nil;
    Cmd->Blit = nil;
    Cmd->Flags &= ~MetalFlag_FencePending;
    Cmd->BoundGraphicsPipeline = nullptr;
    Cmd->BoundComputePipeline = nullptr;
    memset(Cmd->ComputeBuffers, 0, sizeof(Cmd->ComputeBuffers));
    memset(Cmd->ComputeOffsets, 0, sizeof(Cmd->ComputeOffsets));
    Cmd->ComputeAccelerationStructure = nullptr;

    for (uint32_t i = 0; i < COUNT(Cmd->VertexBuffers); ++i) {
        Cmd->VertexBuffers[i] = nullptr;
        Cmd->VertexOffsets[i] = 0;
    }

    Cmd->IndexBuffer = nullptr;
    Cmd->PassConstantHead = CbvOffset(rhi->Limits.FrameConstantSize);
    Cmd->DrawConstantHead =
        Cmd->PassConstantHead + (uint64_t)rhi->Limits.MaxPassCount * CbvOffset(rhi->Limits.PassConstantSize);

    Cmd->PassCount = 0;
    Cmd->DrawCount = 0;
}

static void
RhiDestroyCmdList(rhi_cmdlist Cmd)
{
    MetalWaitCmd(Cmd);

    while (Cmd->BuildBuffers) {
        rhi_buffer Buffer = Cmd->BuildBuffers;
        Cmd->BuildBuffers = Buffer->NextBuild;
        RhiDestroyBuffer(Buffer);
    }

    [Cmd->CommandBuffer release];
    [Cmd->Fence release];
    RhiDestroyBuffer(Cmd->Constants);
    *Cmd = rhi_cmdlist_data{};
}
