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

    id<MTLArgumentEncoder> Encoder = [rhi->Dev newArgumentEncoderWithArguments:@[ Argument ]];
    MetalCheck(Encoder, nil);

    return Encoder;
}

static void
WriteDescriptorTables(alloc* Scratch)
{
    for (uint32_t i = 0; i < rhi->Limits.SampledTextureViewsCount; ++i) {
        rhi_texture_view View = &rhi->SampledTextureViews[i];
        if (View->DescriptorDirty) {
            [rhi->TextureEncoder setTexture:View->View atIndex:i];
            View->DescriptorDirty = false;
        }
    }

    for (uint32_t i = 0; i < rhi->Limits.SamplersCount; ++i) {
        rhi_sampler Sampler = &rhi->Samplers[i];
        if (Sampler->DescriptorDirty) {
            [rhi->SamplerEncoder setSamplerState:Sampler->Sampler atIndex:i];
            Sampler->DescriptorDirty = false;
        }
    }
}

static void
RhiBootstrap(alloc* Scratch, rhi_init_desc* Config)
{
    DASSERT(!rhi && Config);

    rhi = PUSH_ALLOC(&PermanentAlloc, rhi_state, 1);
    rhi->ClearColor[3] = 1.0f;
    MetalBootstrapPool();
    rhi->Limits = Config->Limits;
    DASSERT(!Config->PreserveOutput);
    DASSERT(rhi->Limits.CmdListsCount && rhi->Limits.BuffersCount > rhi->Limits.CmdListsCount);
    DASSERT(rhi->Limits.FrameConstantSize && rhi->Limits.PassConstantSize && rhi->Limits.DrawConstantSize);
    DASSERT(rhi->Limits.MaxPassCount && rhi->Limits.MaxDrawCount);
    DASSERT(rhi->Limits.SampledTextureViewsCount && rhi->Limits.SamplersCount);

    rhi->Dev = MTLCreateSystemDefaultDevice();
    MetalCheck(rhi->Dev, nil);
    rhi->Capabilities.Flags |= Capability_Compute;
    rhi->Capabilities.Flags &= ~Capability_RayQuery;

    if (Config->EnableRayTracing && DeviceGetGraphicsLimits().RayQuery && rhi->Dev.supportsRaytracing)
        rhi->Capabilities.Flags |= Capability_RayQuery;

    ASSERT_ALWAYS(rhi->Dev.argumentBuffersSupport == MTLArgumentBuffersTier2,
                  "Metal backend requires argument buffers tier 2");

    ASSERT_ALWAYS(rhi->Limits.SamplersCount <= rhi->Dev.maxArgumentBufferSamplerCount);

    DLOG("Metal device: %s", [rhi->Dev.name UTF8String]);
    rhi->GraphicsQueue.Queue = [rhi->Dev newCommandQueue];
    MetalCheck(rhi->GraphicsQueue.Queue, nil);
    rhi->CmdLists = PUSH_ALLOC(&PermanentAlloc, rhi_cmdlist_data, rhi->Limits.CmdListsCount);
    rhi->Buffers = PUSH_ALLOC(&PermanentAlloc, rhi_buffer_data, rhi->Limits.BuffersCount);
    rhi->Textures = PUSH_ALLOC(&PermanentAlloc, rhi_texture_data, rhi->Limits.TexturesCount);
    rhi->Heaps = PUSH_ALLOC(&PermanentAlloc, rhi_heap_data, rhi->Limits.HeapsCount);
    rhi->DepthStencilViews = PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, rhi->Limits.DepthStencilViewsCount);
    rhi->RenderTargetViews = PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, rhi->Limits.RenderTargetViewsCount);
    rhi->SampledTextureViews = PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, rhi->Limits.SampledTextureViewsCount);
    rhi->Samplers = PUSH_ALLOC(&PermanentAlloc, rhi_sampler_data, rhi->Limits.SamplersCount);
    rhi->Shaders = PUSH_ALLOC(&PermanentAlloc, rhi_shader_data, rhi->Limits.ShadersCount);
    rhi->GraphicsPipelines =
        PUSH_ALLOC(&PermanentAlloc, rhi_graphics_pipeline_data, rhi->Limits.GraphicsPipelinesCount);

    rhi->ComputePipelines = PUSH_ALLOC(&PermanentAlloc, rhi_compute_pipeline_data, rhi->Limits.ComputePipelinesCount);

    DASSERT(rhi->Limits.AccelerationStructuresCount <= RHI_MAX_ACCELERATION_STRUCTURES);
    rhi->AccelerationStructures =
        PUSH_ALLOC(&PermanentAlloc, rhi_acceleration_structure_data, rhi->Limits.AccelerationStructuresCount);

    rhi->TextureEncoder = MetalCreateArgumentEncoder(MTLDataTypeTexture, rhi->Limits.SampledTextureViewsCount);
    rhi->SamplerEncoder = MetalCreateArgumentEncoder(MTLDataTypeSampler, rhi->Limits.SamplersCount);
    rhi->TextureTable =
        [rhi->Dev newBufferWithLength:rhi->TextureEncoder.encodedLength
                              options:MTLResourceStorageModeShared | MTLResourceHazardTrackingModeUntracked];

    rhi->SamplerTable =
        [rhi->Dev newBufferWithLength:rhi->SamplerEncoder.encodedLength
                              options:MTLResourceStorageModeShared | MTLResourceHazardTrackingModeUntracked];

    MetalCheck(rhi->TextureTable, nil);
    MetalCheck(rhi->SamplerTable, nil);
    memset(rhi->TextureTable.contents, 0, rhi->TextureTable.length);
    memset(rhi->SamplerTable.contents, 0, rhi->SamplerTable.length);
    [rhi->TextureEncoder setArgumentBuffer:rhi->TextureTable offset:0];
    [rhi->SamplerEncoder setArgumentBuffer:rhi->SamplerTable offset:0];
    rhi->GraphicsQueue.Cmd = RhiCreateCmdList("graphics", QueueType_Graphics);
    MetalBootstrapOutput(Config);
}

