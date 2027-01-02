static rhi_capabilities
RhiGetCapabilities()
{
    return RhiState->Capabilities;
}

static uint32_t
RhiGetStorageBufferOffsetAlignment()
{
    return 4;
}

static rhi_compute_pipeline
RhiCreateComputePipeline(alloc* Scratch, const char* Name, rhi_compute_pipeline_desc* Desc)
{
    DASSERT(Scratch);

    RhiValidateComputePipeline(Desc);
    DASSERT((RhiState->Capabilities.Flags & Capability_Compute) &&
            (!Desc->RayQuery || (RhiState->Capabilities.Flags & Capability_RayQuery)));

#ifndef NDEBUG
    MTLFunctionType FunctionType = Desc->Shader->Function.functionType;
    DASSERT(FunctionType == MTLFunctionTypeKernel);
#endif

    rhi_compute_pipeline Pipeline = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.ComputePipelinesCount; ++i) {
        if (!RhiState->ComputePipelines[i].Pipeline) {
            Pipeline = &RhiState->ComputePipelines[i];
            break;
        }
    }

    DASSERT(Pipeline, "Metal compute pipeline pool exhausted");

    MTLComputePipelineDescriptor* Native = [[MTLComputePipelineDescriptor alloc] init];
    Native.computeFunction = Desc->Shader->Function;
#if RHI_NAMES
    Native.label = MetalString(Name);
#endif
    NSError* Error = nil;
    Pipeline->Pipeline = [RhiState->Dev newComputePipelineStateWithDescriptor:Native
                                                                 options:MTLPipelineOptionNone
                                                              reflection:nil
                                                                   error:&Error];

    [Native release];
    MetalCheck(Pipeline->Pipeline, Error);

#ifndef NDEBUG
    NSUInteger MaxThreads = Pipeline->Pipeline.maxTotalThreadsPerThreadgroup;
    DASSERT((uint64_t)Desc->ThreadsX * Desc->ThreadsY * Desc->ThreadsZ <= MaxThreads);
#endif

    Pipeline->ThreadsX = Desc->ThreadsX;
    Pipeline->ThreadsY = Desc->ThreadsY;
    Pipeline->ThreadsZ = Desc->ThreadsZ;
    Pipeline->BufferMask = Desc->BufferMask;
    Pipeline->RayQuery = Desc->RayQuery;

    return Pipeline;
}

static void
RhiDestroyComputePipeline(rhi_compute_pipeline Pipeline)
{
    [Pipeline->Pipeline release];
    *Pipeline = rhi_compute_pipeline_data{};
}

static void
RhiCmdBindComputePipeline(rhi_cmdlist Cmd, rhi_compute_pipeline Pipeline)
{
    DASSERT(Cmd && Cmd->CommandBuffer && !Cmd->Pass && Pipeline && Pipeline->Pipeline);

    Cmd->BoundComputePipeline = Pipeline;
}

static void
RhiCmdBindComputeBuffer(rhi_cmdlist Cmd, uint32_t Slot, rhi_buffer Buffer, uint64_t Offset)
{
    DASSERT(Cmd && Cmd->CommandBuffer && !Cmd->Pass && Slot < RHI_MAX_COMPUTE_BUFFERS);

    uint32_t Alignment = RhiGetStorageBufferOffsetAlignment();
    DASSERT(Buffer && (Buffer->Usage & BufferUsage_Storage) && Offset < Buffer->Size && !(Offset % Alignment));

    Cmd->ComputeBuffers[Slot] = Buffer;
    Cmd->ComputeOffsets[Slot] = Offset;
}

static void
RhiCmdBindComputeAccelerationStructure(rhi_cmdlist Cmd, rhi_acceleration_structure Structure)
{
    DASSERT(Cmd && Cmd->CommandBuffer && !Cmd->Pass && Structure && Structure->InstanceCapacity && Structure->Built);

    Cmd->ComputeAccelerationStructure = Structure;
}

static void
RhiSetComputeConstant(rhi_cmdlist Cmd, byteview Data)
{
    DASSERT(Cmd && Cmd->CommandBuffer && !Cmd->Pass && Cmd->DrawCount < RhiState->Limits.MaxDrawCount &&
            Data.Size <= RhiState->Limits.DrawConstantSize);

    memcpy(RhiMapBuffer(Cmd->Constants) + Cmd->DrawConstantHead, Data.Data, Data.Size);
}

static void
RhiCmdDispatch(rhi_cmdlist Cmd, uint32_t X, uint32_t Y, uint32_t Z)
{
    DASSERT(Cmd && Cmd->CommandBuffer && !Cmd->Pass && Cmd->BoundComputePipeline && X && Y && Z);
    DASSERT(X <= 65535 && Y <= 65535 && Z <= 65535 && Cmd->DrawCount < RhiState->Limits.MaxDrawCount);

    MetalEndRender(Cmd);
    MetalEndBlit(Cmd);

    rhi_compute_pipeline Pipeline = Cmd->BoundComputePipeline;
    id<MTLComputeCommandEncoder> Encoder = [Cmd->CommandBuffer computeCommandEncoder];
    MetalCheck(Encoder, nil);

    if (Cmd->Flags & MetalFlag_FencePending)
        [Encoder waitForFence:Cmd->Fence];

    [Encoder setComputePipelineState:Pipeline->Pipeline];
    [Encoder setBuffer:Cmd->Constants->Buffer offset:Cmd->DrawConstantHead atIndex:0];
    [Encoder setBuffer:RhiState->TextureTable offset:0 atIndex:3];
    [Encoder setBuffer:RhiState->SamplerTable offset:0 atIndex:4];

    for (uint32_t i = 0; i < RhiState->Limits.SampledTextureViewsCount; ++i) {
        if (RhiState->SampledTextureViews[i].View)
            [Encoder useResource:RhiState->SampledTextureViews[i].View usage:MTLResourceUsageRead];
    }

    for (uint32_t i = 0; i < RHI_MAX_COMPUTE_BUFFERS; ++i) {
        if (!(Pipeline->BufferMask & (1u << i)))
            continue;

        rhi_buffer Buffer = Cmd->ComputeBuffers[i];
        DASSERT(Buffer);

        [Encoder setBuffer:Buffer->Buffer offset:Cmd->ComputeOffsets[i] atIndex:5 + i];
        Buffer->State = BufferState_ShaderWrite;
    }

    if (Pipeline->RayQuery) {
        rhi_acceleration_structure Structure = Cmd->ComputeAccelerationStructure;
        DASSERT(Structure && Structure->Built);

        [Encoder setAccelerationStructure:Structure->Structure atBufferIndex:9];

        for (uint32_t i = 0; i < Structure->ChildCount; ++i)
            [Encoder useResource:Structure->Children[i]->Structure usage:MTLResourceUsageRead];
    }

    [Encoder
         dispatchThreadgroups:MTLSizeMake(X, Y, Z)
        threadsPerThreadgroup:MTLSizeMake(Pipeline->ThreadsX, Pipeline->ThreadsY, Pipeline->ThreadsZ)];

    [Encoder updateFence:Cmd->Fence];
    [Encoder endEncoding];
    Cmd->Flags |= MetalFlag_FencePending;
    Cmd->DrawConstantHead += CbvOffset(RhiState->Limits.DrawConstantSize);
    ++Cmd->DrawCount;
}
