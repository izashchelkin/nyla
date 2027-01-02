static uint32_t
RhiGetTextureCopyRowPitch(rhi_texture_format Format, uint32_t Width)
{
    return TextureCopyRowBytes(Format, Width);
}

static bool
RhiSupportsTextureFormat(rhi_texture_format Format)
{
    return Format > TextureFormatNone && Format <= D32_Float_S8_UINT &&
           (!IsBlockCompressed(Format) || RhiState->Dev.supportsBCTextureCompression);
}

static MTLTextureDescriptor*
MetalTextureDescriptor(uint32_t Width, uint32_t Height, uint32_t MipLevels, rhi_texture_usage Usage,
                       rhi_texture_format Format)
{
    MTLTextureDescriptor* Desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MetalTextureFormat(Format)
                                                                                    width:Width
                                                                                   height:Height
                                                                                mipmapped:NO];

    Desc.mipmapLevelCount = MipLevels ? MipLevels : 1;
    Desc.storageMode = MTLStorageModePrivate;
    Desc.hazardTrackingMode = MTLHazardTrackingModeUntracked;
    Desc.usage = MTLTextureUsagePixelFormatView;

    if (Usage & (TextureUsage_ShaderSampled | TextureUsage_TransferSrc))
        Desc.usage |= MTLTextureUsageShaderRead;

    if (Usage & (TextureUsage_ColorTarget | TextureUsage_DepthStencil))
        Desc.usage |= MTLTextureUsageRenderTarget;

    if (Usage & TextureUsage_Storage)
        Desc.usage |= MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;

    return Desc;
}

static rhi_texture
MetalAllocateTexture(uint32_t Width, uint32_t Height, uint32_t MipLevels, rhi_memory_usage MemoryUsage,
                     rhi_texture_usage Usage, rhi_texture_format Format)
{
    ValidateTextureDescription(Width, Height, MipLevels, MemoryUsage, Format);

#ifndef NDEBUG
    bool Supported = RhiSupportsTextureFormat(Format);
    DASSERT(Supported, "device does not support texture format");
#endif

    for (uint32_t i = 0; i < RhiState->Limits.TexturesCount; ++i) {
        if (!RhiState->Textures[i].Texture)
            return &RhiState->Textures[i];
    }

    DASSERT(false, "Metal texture pool exhausted");

    return nullptr;
}

static rhi_texture
RhiCreateTexture(const char* Name, uint32_t Width, uint32_t Height, uint32_t MipLevels, rhi_memory_usage MemoryUsage,
                 rhi_texture_usage Usage, rhi_texture_format Format)
{
    rhi_texture Texture = MetalAllocateTexture(Width, Height, MipLevels, MemoryUsage, Usage, Format);

    MTLTextureDescriptor* Desc = MetalTextureDescriptor(Width, Height, MipLevels, Usage, Format);
    Texture->Texture = [RhiState->Dev newTextureWithDescriptor:Desc];
    MetalCheck(Texture->Texture, nil);
    Texture->Format = Format;
    Texture->Usage = Usage;
    Texture->MemorySize = ChargeTextureMemory(Format, Width, Height, MipLevels);
#if RHI_NAMES
    Texture->Texture.label = MetalString(Name);
#endif
    return Texture;
}

static rhi_allocation_info
RhiGetTextureAllocationInfo(uint32_t Width, uint32_t Height, uint32_t MipLevels, rhi_texture_usage Usage,
                            rhi_texture_format Format)
{
    ValidateTextureDescription(Width, Height, MipLevels, MemoryUsage_GpuOnly, Format);

    MTLTextureDescriptor* Desc = MetalTextureDescriptor(Width, Height, MipLevels, Usage, Format);
    MTLSizeAndAlign SizeAndAlign = [RhiState->Dev heapTextureSizeAndAlignWithDescriptor:Desc];

    return rhi_allocation_info{SizeAndAlign.size, SizeAndAlign.align};
}

static rhi_heap
RhiCreateHeap(const char* Name, rhi_heap_kind Kind, uint64_t Size)
{
    ValidateHeapDescription(Kind, Size);

    rhi_heap Heap = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.HeapsCount; ++i) {
        if (!RhiState->Heaps[i].Heap) {
            Heap = &RhiState->Heaps[i];
            break;
        }
    }

    DASSERT(Heap, "Metal heap pool exhausted");

    MTLHeapDescriptor* Desc = [MTLHeapDescriptor new];
    Desc.type = MTLHeapTypePlacement;
    Desc.storageMode = MTLStorageModePrivate;
    Desc.hazardTrackingMode = MTLHazardTrackingModeUntracked;
    Desc.size = Size;

    *Heap = rhi_heap_data{};
    Heap->Heap = [RhiState->Dev newHeapWithDescriptor:Desc];
    [Desc release];
    MetalCheck(Heap->Heap, nil);
    Heap->Kind = Kind;
    Heap->Size = Size;
    MemChargeGpu(Size);
#if RHI_NAMES
    Heap->Heap.label = MetalString(Name);
#endif
    return Heap;
}

static rhi_texture
RhiCreatePlacedTexture(const char* Name, rhi_heap Heap, uint64_t Offset, uint32_t Width, uint32_t Height,
                       uint32_t MipLevels, rhi_texture_usage Usage, rhi_texture_format Format)
{
    DASSERT(Heap && Heap->Heap, "invalid heap");

    rhi_texture Texture = MetalAllocateTexture(Width, Height, MipLevels, MemoryUsage_GpuOnly, Usage, Format);
    MTLTextureDescriptor* Desc = MetalTextureDescriptor(Width, Height, MipLevels, Usage, Format);
    MTLSizeAndAlign SizeAndAlign = [RhiState->Dev heapTextureSizeAndAlignWithDescriptor:Desc];
    ValidateTexturePlacement(Heap->Kind, Heap->Size, Offset, Usage,
                             rhi_allocation_info{SizeAndAlign.size, SizeAndAlign.align});

#ifndef NDEBUG
    for (uint32_t i = 0; i < RhiState->Limits.TexturesCount; ++i) {
        rhi_texture Other = RhiState->Textures + i;
        bool Overlaps = Other->Heap == Heap &&
                        PlacementsOverlap(Offset, SizeAndAlign.size, Other->HeapOffset, Other->HeapSize);
        DASSERT(!Overlaps, "placed texture overlaps a live placed texture");
    }
#endif

    Texture->Texture = [Heap->Heap newTextureWithDescriptor:Desc offset:Offset];
    MetalCheck(Texture->Texture, nil);
    Texture->Format = Format;
    Texture->Usage = Usage;
    Texture->Heap = Heap;
    Texture->HeapOffset = Offset;
    Texture->HeapSize = SizeAndAlign.size;
    ++Heap->Placed;
#if RHI_NAMES
    Texture->Texture.label = MetalString(Name);
#endif
    return Texture;
}

static void
RhiDestroyHeap(rhi_heap Heap)
{
    DASSERT(Heap && Heap->Heap && !Heap->Placed, "destroy placed textures before their heap");

    [Heap->Heap release];
    MemUnchargeGpu(Heap->Size);
    *Heap = rhi_heap_data{};
}

static rhi_texture_view
MetalCreateTextureView(rhi_texture_view_data* Pool, uint32_t Count, const char* Name, rhi_texture Texture,
                       rhi_texture_format Format, bool Sampled)
{
    DASSERT(Texture && Texture->Texture);

    rhi_texture_view View = nullptr;

    for (uint32_t i = 0; i < Count; ++i) {
        if (!Pool[i].View) {
            View = &Pool[i];
            break;
        }
    }

    DASSERT(View, "Metal texture view pool exhausted");

    if (Format == TextureFormatNone)
        Format = Texture->Format;

    View->View =
        [Texture->Texture newTextureViewWithPixelFormat:MetalTextureFormat(Format)
                                            textureType:MTLTextureType2D
                                                 levels:NSMakeRange(0, Sampled ? Texture->Texture.mipmapLevelCount : 1)
                                                 slices:NSMakeRange(0, 1)];

    MetalCheck(View->View, nil);
    View->Texture = Texture;
    View->DescriptorDirty = true;
#if RHI_NAMES
    View->View.label = MetalString(Name);
#endif
    return View;
}

static rhi_sampled_texture_view
RhiCreateSampledTextureView(const char* Name, rhi_texture Texture, rhi_texture_format Format)
{
    rhi_sampled_texture_view View = MetalCreateTextureView(
        RhiState->SampledTextureViews, RhiState->Limits.SampledTextureViewsCount, Name, Texture, Format, true);

    rhi_cmdlist Cmd = RhiState->GraphicsQueue.Cmd;
    if (Cmd->Render)
        [Cmd->Render useResource:View->View
                           usage:MTLResourceUsageRead
                          stages:MTLRenderStageVertex | MTLRenderStageFragment];

    return View;
}

static rhi_render_target_view
RhiCreateRenderTargetView(const char* Name, rhi_texture Texture, rhi_texture_format Format)
{
    return MetalCreateTextureView(RhiState->RenderTargetViews, RhiState->Limits.RenderTargetViewsCount, Name, Texture, Format,
                                  false);
}

static rhi_depth_stencil_view
RhiCreateDepthStencilView(const char* Name, rhi_texture Texture, rhi_texture_format Format)
{
    bool Depth = IsDepthFormat(Texture->Format);
    DASSERT(Depth);

    return MetalCreateTextureView(RhiState->DepthStencilViews, RhiState->Limits.DepthStencilViewsCount, Name, Texture, Format,
                                  false);
}

static void
RhiCmdTransitionTexture(rhi_cmdlist Cmd, rhi_texture Texture, rhi_texture_state State)
{
    DASSERT(Cmd && Cmd->CommandBuffer && Texture && Texture->Texture);

    if (Texture->State != State)
        MetalEndRender(Cmd);

    if (Cmd->Blit && Texture->BlitEncoder == Cmd->BlitEncoder)
        MetalEndBlit(Cmd);

    Texture->State = State;
}

static void
RhiCmdCopyTextureRegions(rhi_cmdlist Cmd, rhi_texture Dst, rhi_buffer Src, rhi_texture_copy_region* Regions,
                         uint32_t RegionCount)
{
    if (!RegionCount)
        return;

    DASSERT(Regions && Cmd && Dst && Dst->Texture && Src && Src->Buffer, "invalid texture upload resources");
    DASSERT(Dst->Usage & TextureUsage_TransferDst, "texture upload requires TransferDst usage");
    DASSERT(Src->Usage & BufferUsage_CopySrc, "texture upload requires CopySrc buffer usage");
    DASSERT(Dst->State == TextureState_TransferDst, "texture upload requires TransferDst state");

    RhiCmdTransitionBuffer(Cmd, Src, BufferState_CopySrc);

    for (uint32_t Index = 0; Index < RegionCount; ++Index) {
        rhi_texture_copy_region* Region = Regions + Index;
        ValidateTextureCopyRegion(Dst->Format, (uint32_t)Dst->Texture.width, (uint32_t)Dst->Texture.height,
                                  (uint32_t)Dst->Texture.mipmapLevelCount, Region);

        uint32_t Pitch =
            Region->SrcRowPitch ? Region->SrcRowPitch : RhiGetTextureCopyRowPitch(Dst->Format, Region->Width);

        ValidateTextureBufferCopy(Dst->Format, Region->Width, Region->Height, Pitch, Region->SrcOffset, Src->Size, 1,
                                  1);

        uint64_t MaxPitch = (uint64_t)RHI_MAX_TEXTURE_SIZE * TextureCopyBlockBytes(Dst->Format);
        DASSERT(Pitch <= MaxPitch, "Metal texture copy pitch exceeds device limits");

        [MetalBlit(Cmd) copyFromBuffer:Src->Buffer
                          sourceOffset:Region->SrcOffset
                     sourceBytesPerRow:Pitch
                   sourceBytesPerImage:0
                            sourceSize:MTLSizeMake(Region->Width, Region->Height, 1)
                             toTexture:Dst->Texture
                      destinationSlice:0
                      destinationLevel:Region->MipLevel
                     destinationOrigin:MTLOriginMake(Region->X, Region->Y, 0)];

        Src->BlitEncoder = Cmd->BlitEncoder;
        Dst->BlitEncoder = Cmd->BlitEncoder;
    }
}

static void
RhiCmdCopyTexture(rhi_cmdlist Cmd, rhi_texture Dst, uint32_t MipLevel, rhi_buffer Src, uint32_t SrcOffset,
                  uint32_t SrcRowPitch)
{
    DASSERT(Dst && Dst->Texture);

#ifndef NDEBUG
    NSUInteger MipCount = Dst->Texture.mipmapLevelCount;
    DASSERT(MipLevel < MipCount);
#endif

    rhi_texture_copy_region Region{MipLevel,
                                   0,
                                   0,
                                   MAX(1u, (uint32_t)Dst->Texture.width >> MipLevel),
                                   MAX(1u, (uint32_t)Dst->Texture.height >> MipLevel),
                                   SrcOffset,
                                   SrcRowPitch};

    RhiCmdCopyTextureRegions(Cmd, Dst, Src, &Region, 1);
}

static void
RhiCmdCopyTextureRegion(rhi_cmdlist Cmd, rhi_texture Dst, rhi_texture Src, rhi_texture_rect_copy* Copy)
{
    DASSERT(Cmd && !Cmd->Pass && Dst && Dst->Texture && Src && Src->Texture && Dst != Src);
    DASSERT((Dst->Usage & TextureUsage_TransferDst) && (Src->Usage & TextureUsage_TransferSrc));
    DASSERT(Dst->State == TextureState_TransferDst && Src->State == TextureState_TransferSrc);
    ValidateTextureRegionCopy(Dst->Format, (uint32_t)Dst->Texture.width, (uint32_t)Dst->Texture.height,
                              Src->Format, (uint32_t)Src->Texture.width, (uint32_t)Src->Texture.height, Copy);

    [MetalBlit(Cmd) copyFromTexture:Src->Texture
                      sourceSlice:0
                      sourceLevel:0
                     sourceOrigin:MTLOriginMake(Copy->SrcX, Copy->SrcY, 0)
                       sourceSize:MTLSizeMake(Copy->Width, Copy->Height, 1)
                        toTexture:Dst->Texture
                 destinationSlice:0
                 destinationLevel:0
                destinationOrigin:MTLOriginMake(Copy->DstX, Copy->DstY, 0)];

    Src->BlitEncoder = Cmd->BlitEncoder;
    Dst->BlitEncoder = Cmd->BlitEncoder;
}

static id<MTLRenderPipelineState>
MetalScalePipeline(MTLPixelFormat Format)
{
    if (RhiState->ScalePipeline) {
        DASSERT(RhiState->ScalePipelineFormat == Format);

        return RhiState->ScalePipeline;
    }

    const char* Source = "#include <metal_stdlib>\n"
                         "using namespace metal;\n"
                         "struct scale_vertex { float4 Position [[position]]; };\n"
                         "vertex scale_vertex ScaleVertex(uint Id [[vertex_id]])\n"
                         "{\n"
                         "    float2 Uv = float2((Id << 1) & 2, Id & 2);\n"
                         "    return scale_vertex{float4(Uv * 2 - 1, 0, 1)};\n"
                         "}\n"
                         "fragment float4 ScaleFragment(scale_vertex In [[stage_in]], texture2d<float> Source [[texture(0)]],\n"
                         "                              constant uint& Scale [[buffer(0)]])\n"
                         "{\n"
                         "    return Source.read(uint2(In.Position.xy) / Scale);\n"
                         "}\n";

    NSError* Error = nil;
    id<MTLLibrary> Library = [RhiState->Dev newLibraryWithSource:[NSString stringWithUTF8String:Source] options:nil error:&Error];
    MetalCheck(Library, Error);

    MTLRenderPipelineDescriptor* Desc = [[MTLRenderPipelineDescriptor alloc] init];
    Desc.vertexFunction = [[Library newFunctionWithName:@"ScaleVertex"] autorelease];
    Desc.fragmentFunction = [[Library newFunctionWithName:@"ScaleFragment"] autorelease];
    Desc.colorAttachments[0].pixelFormat = Format;
#if RHI_NAMES
    Desc.label = @"ScaleOutput";
#endif
    RhiState->ScalePipeline = [RhiState->Dev newRenderPipelineStateWithDescriptor:Desc error:&Error];
    [Desc release];
    [Library release];
    MetalCheck(RhiState->ScalePipeline, Error);
    RhiState->ScalePipelineFormat = Format;

    return RhiState->ScalePipeline;
}

static void
RhiCmdScaleTexture(rhi_cmdlist Cmd, rhi_texture Dst, rhi_texture Src, uint32_t Scale)
{
    DASSERT(Cmd && Cmd->CommandBuffer && !Cmd->Pass && Dst && Dst->Texture && Src && Src->Texture && Dst != Src);
    DASSERT((Dst->Usage & TextureUsage_ColorTarget) && (Src->Usage & TextureUsage_TransferSrc) && Scale > 1);
    DASSERT(Dst->Format == Src->Format);
    DASSERT(Dst->State == TextureState_ColorTarget && Src->State == TextureState_ShaderRead);

#ifndef NDEBUG
    bool Fits = Src->Texture.width * Scale <= Dst->Texture.width &&
                Src->Texture.height * Scale <= Dst->Texture.height;
    DASSERT(Fits);
#endif

    MetalEndRender(Cmd);
    MetalEndBlit(Cmd);

    MTLRenderPassDescriptor* Pass = [MTLRenderPassDescriptor renderPassDescriptor];
    Pass.colorAttachments[0].texture = Dst->Texture;
    Pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    Pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    Pass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);

    id<MTLRenderCommandEncoder> Encoder = [Cmd->CommandBuffer renderCommandEncoderWithDescriptor:Pass];
    MetalCheck(Encoder, nil);

    if (Cmd->Flags & MetalFlag_FencePending)
        [Encoder waitForFence:Cmd->Fence beforeStages:MTLRenderStageFragment];

    [Encoder setRenderPipelineState:MetalScalePipeline(Dst->Texture.pixelFormat)];
    [Encoder setViewport:MTLViewport{0, 0, (double)(Src->Texture.width * Scale), (double)(Src->Texture.height * Scale), 0, 1}];
    [Encoder setFragmentTexture:Src->Texture atIndex:0];
    [Encoder setFragmentBytes:&Scale length:sizeof(Scale) atIndex:0];
    [Encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [Encoder updateFence:Cmd->Fence afterStages:MTLRenderStageFragment];
    [Encoder endEncoding];
    Cmd->Flags |= MetalFlag_FencePending;
}

static void
RhiCmdCopyTexture(rhi_cmdlist Cmd, rhi_texture Dst, rhi_texture Src)
{
    DASSERT(Cmd && Dst && Dst->Texture && Src && Src->Texture && Dst != Src, "invalid texture copy resources");
    DASSERT((Dst->Usage & TextureUsage_TransferDst) && (Src->Usage & TextureUsage_TransferSrc),
            "texture copy requires transfer usage");

    DASSERT(Dst->State == TextureState_TransferDst && Src->State == TextureState_TransferSrc,
            "texture copy requires transfer states");

    ValidateTextureCopy(Dst->Format, (uint32_t)Dst->Texture.width, (uint32_t)Dst->Texture.height,
                        (uint32_t)Dst->Texture.mipmapLevelCount, Src->Format, (uint32_t)Src->Texture.width,
                        (uint32_t)Src->Texture.height, (uint32_t)Src->Texture.mipmapLevelCount);

    if (IsDepthFormat(Src->Format) != IsDepthFormat(Dst->Format)) {
        for (uint32_t Mip = 0; Mip < Src->Texture.mipmapLevelCount; ++Mip) {
            uint32_t Width = MAX(1u, (uint32_t)Src->Texture.width >> Mip);
            uint32_t Height = MAX(1u, (uint32_t)Src->Texture.height >> Mip);
            uint32_t Pitch = RhiGetTextureCopyRowPitch(Src->Format, Width);
            id<MTLBuffer> Buffer =
                [RhiState->Dev newBufferWithLength:(uint64_t)Pitch * Height
                                      options:MTLResourceStorageModePrivate | MTLResourceHazardTrackingModeUntracked];

            MetalCheck(Buffer, nil);
            [MetalBlit(Cmd) copyFromTexture:Src->Texture
                                sourceSlice:0
                                sourceLevel:Mip
                               sourceOrigin:MTLOriginMake(0, 0, 0)
                                 sourceSize:MTLSizeMake(Width, Height, 1)
                                   toBuffer:Buffer
                          destinationOffset:0
                     destinationBytesPerRow:Pitch
                   destinationBytesPerImage:0];

            Src->BlitEncoder = Cmd->BlitEncoder;
            MetalEndBlit(Cmd);
            [MetalBlit(Cmd) copyFromBuffer:Buffer
                              sourceOffset:0
                         sourceBytesPerRow:Pitch
                       sourceBytesPerImage:0
                                sourceSize:MTLSizeMake(Width, Height, 1)
                                 toTexture:Dst->Texture
                          destinationSlice:0
                          destinationLevel:Mip
                         destinationOrigin:MTLOriginMake(0, 0, 0)];

            Dst->BlitEncoder = Cmd->BlitEncoder;
            [Buffer release];
        }

        return;
    }

    id<MTLTexture> Source = Src->Texture;

    if (Src->Format != Dst->Format) {
        Source = [Src->Texture newTextureViewWithPixelFormat:Dst->Texture.pixelFormat];
        MetalCheck(Source, nil);
    }

    [MetalBlit(Cmd) copyFromTexture:Source
                        sourceSlice:0
                        sourceLevel:0
                          toTexture:Dst->Texture
                   destinationSlice:0
                   destinationLevel:0
                         sliceCount:1
                         levelCount:Src->Texture.mipmapLevelCount];

    Src->BlitEncoder = Cmd->BlitEncoder;
    Dst->BlitEncoder = Cmd->BlitEncoder;

    if (Source != Src->Texture)
        [Source release];
}

static void
RhiCmdCopyTextureToBuffer(rhi_cmdlist Cmd, rhi_texture Src, uint32_t MipLevel, rhi_buffer Dst, uint32_t DstOffset)
{
    DASSERT(Cmd && Src && Src->Texture && Dst && Dst->Buffer, "invalid texture readback resources");
    DASSERT((Src->Usage & TextureUsage_TransferSrc) && (Dst->Usage & BufferUsage_CopyDst),
            "texture readback requires transfer usage");

    DASSERT(Src->State == TextureState_TransferSrc, "texture readback requires TransferSrc state");

#ifndef NDEBUG
    NSUInteger MipCount = Src->Texture.mipmapLevelCount;
    DASSERT(MipLevel < MipCount, "invalid texture readback mip");
#endif

    uint32_t Width = MAX(1u, (uint32_t)Src->Texture.width >> MipLevel);
    uint32_t Height = MAX(1u, (uint32_t)Src->Texture.height >> MipLevel);
    uint32_t RowPitch = RhiGetTextureCopyRowPitch(Src->Format, Width);
    ValidateTextureBufferCopy(Src->Format, Width, Height, RowPitch, DstOffset, Dst->Size, 1, 1);
    RhiCmdTransitionBuffer(Cmd, Dst, BufferState_CopyDst);
    [MetalBlit(Cmd) copyFromTexture:Src->Texture
                        sourceSlice:0
                        sourceLevel:MipLevel
                       sourceOrigin:MTLOriginMake(0, 0, 0)
                         sourceSize:MTLSizeMake(Width, Height, 1)
                           toBuffer:Dst->Buffer
                  destinationOffset:DstOffset
             destinationBytesPerRow:RowPitch
           destinationBytesPerImage:0];

    Src->BlitEncoder = Cmd->BlitEncoder;
    Dst->BlitEncoder = Cmd->BlitEncoder;
}

static void
RhiCmdCopyTextureToBuffer(rhi_cmdlist Cmd, rhi_texture Src, rhi_buffer Dst, uint32_t DstOffset)
{
    RhiCmdCopyTextureToBuffer(Cmd, Src, 0, Dst, DstOffset);
}

static rhi_texture
RhiGetTextureFromSampled(rhi_sampled_texture_view View)
{
    return View->Texture;
}

static rhi_texture
RhiGetTextureFromRender(rhi_render_target_view View)
{
    return View->Texture;
}

static rhi_texture
RhiGetTextureFromDepth(rhi_depth_stencil_view View)
{
    return View->Texture;
}

static rhi_texture_info
RhiGetTextureInfo(rhi_texture Texture)
{
    return rhi_texture_info{(uint32_t)Texture->Texture.width, (uint32_t)Texture->Texture.height, Texture->Format};
}

static void
RhiDestroyTexture(rhi_texture Texture)
{
    for (uint32_t i = 0; i < RhiState->Limits.SampledTextureViewsCount; ++i)
        DASSERT(RhiState->SampledTextureViews[i].Texture != Texture, "destroy texture views before their texture");

    for (uint32_t i = 0; i < RhiState->Limits.RenderTargetViewsCount; ++i)
        DASSERT(RhiState->RenderTargetViews[i].Texture != Texture, "destroy texture views before their texture");

    for (uint32_t i = 0; i < RhiState->Limits.DepthStencilViewsCount; ++i)
        DASSERT(RhiState->DepthStencilViews[i].Texture != Texture, "destroy texture views before their texture");

    [Texture->Texture release];

    if (Texture->Heap)
        --Texture->Heap->Placed;

    MemUnchargeGpu(Texture->MemorySize);
    *Texture = rhi_texture_data{};
}

static void
RhiDestroySampledTextureView(rhi_sampled_texture_view View)
{
    [View->View release];
    *View = rhi_texture_view_data{};
    View->DescriptorDirty = true;
}

static void
RhiDestroyRenderTargetView(rhi_render_target_view View)
{
    RhiDestroySampledTextureView(View);
}

static void
RhiDestroyDepthStencilView(rhi_depth_stencil_view View)
{
    RhiDestroySampledTextureView(View);
}
