static id<MTLArgumentEncoder>
MetalCreateArgumentEncoder(MTLDataType Type, uint32_t Count)
{
    MTLArgumentDescriptor* Argument = [MTLArgumentDescriptor argumentDescriptor];
    Argument.dataType = Type;
    Argument.index = 0;
    Argument.arrayLength = Count;
    Argument.access = MTLBindingAccessReadOnly;

    if (Type == MTLDataTypeTexture)
        Argument.textureType = MTLTextureType2D;

    id<MTLArgumentEncoder> Encoder = [RhiState->Dev newArgumentEncoderWithArguments:@[ Argument ]];
    MetalCheck(Encoder, nil);

    return Encoder;
}

static void
WriteDescriptorTables(alloc* Scratch)
{
    for (uint32_t i = 0; i < RhiState->Limits.SampledTextureViewsCount; ++i) {
        rhi_texture_view View = &RhiState->SampledTextureViews[i];
        if (View->DescriptorDirty) {
            [RhiState->TextureEncoder setTexture:View->View atIndex:i];
            View->DescriptorDirty = false;
        }
    }

    for (uint32_t i = 0; i < RhiState->Limits.SamplersCount; ++i) {
        rhi_sampler Sampler = &RhiState->Samplers[i];
        if (Sampler->DescriptorDirty) {
            [RhiState->SamplerEncoder setSamplerState:Sampler->Sampler atIndex:i];
            Sampler->DescriptorDirty = false;
        }
    }
}

static void
RhiBootstrap(alloc* Scratch, rhi_init_desc* Config)
{
    DASSERT(!RhiState && Config);

    RhiState = PUSH_ALLOC(&PermanentAlloc, rhi_state, 1);
    RhiState->ClearColor[3] = 1.0f;
    MetalBootstrapPool();
    RhiState->Limits = Config->Limits;
    DASSERT(!Config->PreserveOutput);
    DASSERT(RhiState->Limits.CmdListsCount && RhiState->Limits.BuffersCount > RhiState->Limits.CmdListsCount);
    DASSERT(RhiState->Limits.FrameConstantSize && RhiState->Limits.PassConstantSize && RhiState->Limits.DrawConstantSize);
    DASSERT(RhiState->Limits.MaxPassCount && RhiState->Limits.MaxDrawCount);
    DASSERT(RhiState->Limits.SampledTextureViewsCount && RhiState->Limits.SamplersCount);

    RhiState->Dev = MTLCreateSystemDefaultDevice();
    MetalCheck(RhiState->Dev, nil);
    RhiState->Capabilities.Flags |= Capability_Compute;
    RhiState->Capabilities.Flags &= ~Capability_RayQuery;

    if (Config->EnableRayTracing && DeviceGetGraphicsLimits().RayQuery && RhiState->Dev.supportsRaytracing)
        RhiState->Capabilities.Flags |= Capability_RayQuery;

    ASSERT_ALWAYS(RhiState->Dev.argumentBuffersSupport == MTLArgumentBuffersTier2,
                  "Metal backend requires argument buffers tier 2");

    ASSERT_ALWAYS(RhiState->Limits.SamplersCount <= RhiState->Dev.maxArgumentBufferSamplerCount);

    DLOG("Metal device: %s", [RhiState->Dev.name UTF8String]);
    RhiState->GraphicsQueue.Queue = [RhiState->Dev newCommandQueue];
    MetalCheck(RhiState->GraphicsQueue.Queue, nil);
    RhiState->CmdLists = PUSH_ALLOC(&PermanentAlloc, rhi_cmdlist_data, RhiState->Limits.CmdListsCount);
    RhiState->Buffers = PUSH_ALLOC(&PermanentAlloc, rhi_buffer_data, RhiState->Limits.BuffersCount);
    RhiState->Textures = PUSH_ALLOC(&PermanentAlloc, rhi_texture_data, RhiState->Limits.TexturesCount);
    RhiState->Heaps = PUSH_ALLOC(&PermanentAlloc, rhi_heap_data, RhiState->Limits.HeapsCount);
    RhiState->DepthStencilViews = PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, RhiState->Limits.DepthStencilViewsCount);
    RhiState->RenderTargetViews = PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, RhiState->Limits.RenderTargetViewsCount);
    RhiState->SampledTextureViews = PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, RhiState->Limits.SampledTextureViewsCount);
    RhiState->Samplers = PUSH_ALLOC(&PermanentAlloc, rhi_sampler_data, RhiState->Limits.SamplersCount);
    RhiState->Shaders = PUSH_ALLOC(&PermanentAlloc, rhi_shader_data, RhiState->Limits.ShadersCount);
    RhiState->GraphicsPipelines =
        PUSH_ALLOC(&PermanentAlloc, rhi_graphics_pipeline_data, RhiState->Limits.GraphicsPipelinesCount);

    RhiState->ComputePipelines = PUSH_ALLOC(&PermanentAlloc, rhi_compute_pipeline_data, RhiState->Limits.ComputePipelinesCount);

    DASSERT(RhiState->Limits.AccelerationStructuresCount <= RHI_MAX_ACCELERATION_STRUCTURES);
    RhiState->AccelerationStructures =
        PUSH_ALLOC(&PermanentAlloc, rhi_acceleration_structure_data, RhiState->Limits.AccelerationStructuresCount);

    RhiState->TextureEncoder = MetalCreateArgumentEncoder(MTLDataTypeTexture, RhiState->Limits.SampledTextureViewsCount);
    RhiState->SamplerEncoder = MetalCreateArgumentEncoder(MTLDataTypeSampler, RhiState->Limits.SamplersCount);
    RhiState->TextureTable =
        [RhiState->Dev newBufferWithLength:RhiState->TextureEncoder.encodedLength
                              options:MTLResourceStorageModeShared | MTLResourceHazardTrackingModeUntracked];

    RhiState->SamplerTable =
        [RhiState->Dev newBufferWithLength:RhiState->SamplerEncoder.encodedLength
                              options:MTLResourceStorageModeShared | MTLResourceHazardTrackingModeUntracked];

    MetalCheck(RhiState->TextureTable, nil);
    MetalCheck(RhiState->SamplerTable, nil);
    memset(RhiState->TextureTable.contents, 0, RhiState->TextureTable.length);
    memset(RhiState->SamplerTable.contents, 0, RhiState->SamplerTable.length);
    [RhiState->TextureEncoder setArgumentBuffer:RhiState->TextureTable offset:0];
    [RhiState->SamplerEncoder setArgumentBuffer:RhiState->SamplerTable offset:0];
    RhiState->GraphicsQueue.Cmd = RhiCreateCmdList("graphics", QueueType_Graphics);
    MetalBootstrapOutput(Config);
}

