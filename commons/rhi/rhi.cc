struct rhi_compute_pipeline_desc
{
    rhi_shader Shader;
    uint32_t   ThreadsX;
    uint32_t   ThreadsY;
    uint32_t   ThreadsZ;
    uint32_t   BufferMask;
    bool       RayQuery;
};

struct rhi_raytracing_geometry
{
    rhi_buffer Vertices;
    uint64_t   VertexOffset;
    uint32_t   VertexCount;
    uint32_t   VertexStride;
    rhi_buffer Indices;
    uint64_t   IndexOffset;
    uint32_t   IndexCount;
    bool       Opaque;
};

struct rhi_raytracing_instance
{
    float                      Transform[3][4];
    rhi_acceleration_structure BottomLevel;
    uint32_t                   Id;
    uint32_t                   Mask;
    uint32_t                   Flags;
};

static bool
IsDepthFormat(rhi_texture_format Format)
{
    return Format == D32_Float || Format == D32_Float_S8_UINT;
}

static bool
IsBlockCompressed(rhi_texture_format Format)
{
    return Format >= BC1_RGBA_UNORM && Format <= BC5_UNORM;
}

static uint32_t
TextureFormatBlockBytes(rhi_texture_format Format)
{
    switch (Format) {
    case BC1_RGBA_UNORM:
    case BC1_RGBA_sRGB:
    case BC4_UNORM: {
        return 8;
    } break;

    case BC3_UNORM:
    case BC3_sRGB:
    case BC5_UNORM: {
        return 16;
    } break;

    default: {
    } break;
    }

    DASSERT(false, "not a block compressed format: %d", (int)Format);

    return 0;
}

static uint32_t
TextureFormatBytesPerPixel(rhi_texture_format Format)
{
    switch (Format) {
    case R8_UNORM: {
        return 1;
    } break;

    case R16_Float: {
        return 2;
    } break;

    case R16G16_Float: {
        return 4;
    } break;

    case R16G16B16A16_Float: {
        return 8;
    } break;

    case R32_Float: {
        return 4;
    } break;

    case R32G32B32A32_Float: {
        return 16;
    } break;

    case R8G8B8A8_UNORM:
    case R8G8B8A8_sRGB:
    case B8G8R8A8_UNORM:
    case B8G8R8A8_sRGB: {
        return 4;
    } break;

    default: {
    } break;
    }

    DASSERT(false, "not an uncompressed color format: %d", (int)Format);

    return 0;
}

static uint32_t
TextureCopyBlockBytes(rhi_texture_format Format)
{
    DASSERT(Format > TextureFormatNone && Format <= D32_Float_S8_UINT, "invalid texture copy format");
    DASSERT(Format != D32_Float_S8_UINT, "packed depth/stencil buffer copies are unsupported");

    if (IsBlockCompressed(Format))
        return TextureFormatBlockBytes(Format);

    return Format == D32_Float ? 4 : TextureFormatBytesPerPixel(Format);
}

static uint32_t
TextureCopyRowBytes(rhi_texture_format Format, uint32_t Width)
{
    uint64_t Blocks = IsBlockCompressed(Format) ? ((uint64_t)Width + 3) / 4 : Width;
    uint64_t Bytes = Blocks * TextureCopyBlockBytes(Format);
    DASSERT(Width && Bytes <= UINT32_MAX, "texture copy row is too large");

    return (uint32_t)Bytes;
}

static uint32_t
TextureCopyRows(rhi_texture_format Format, uint32_t Height)
{
    DASSERT(Height, "texture copy height is zero");

    return IsBlockCompressed(Format) ? (uint32_t)(((uint64_t)Height + 3) / 4) : Height;
}

static void
ValidateTextureBufferCopy(rhi_texture_format Format, uint32_t Width, uint32_t Height, uint32_t Pitch, uint32_t Offset,
                          uint64_t Size, uint32_t PitchAlignment, uint32_t OffsetAlignment)
{
    uint32_t BlockBytes = TextureCopyBlockBytes(Format);
    uint32_t RowBytes = TextureCopyRowBytes(Format, Width);
    DASSERT(Pitch >= RowBytes, "texture copy pitch is too small");
    DASSERT(Pitch % BlockBytes == 0 && Pitch % PitchAlignment == 0, "invalid texture copy pitch alignment");
    DASSERT(Offset % BlockBytes == 0 && Offset % OffsetAlignment == 0, "invalid texture copy offset alignment");

    uint64_t Bytes = (uint64_t)Pitch * (TextureCopyRows(Format, Height) - 1) + RowBytes;
    DASSERT(Offset <= Size && Bytes <= Size - Offset, "texture copy exceeds staging buffer");
}

static void
ValidateTextureCopyRegion(rhi_texture_format Format, uint32_t Width, uint32_t Height, uint32_t MipCount,
                          rhi_texture_copy_region* Region)
{
    DASSERT(Region->MipLevel < MipCount, "invalid texture copy mip");

    Width = MAX(1u, Width >> Region->MipLevel);
    Height = MAX(1u, Height >> Region->MipLevel);
    DASSERT(Region->Width && Region->Height, "empty texture copy region");
    DASSERT(Region->X < Width && Region->Width <= Width - Region->X, "texture copy exceeds mip width");
    DASSERT(Region->Y < Height && Region->Height <= Height - Region->Y, "texture copy exceeds mip height");

    if (IsBlockCompressed(Format)) {
        DASSERT(Region->X % 4 == 0 && Region->Y % 4 == 0, "texture copy origin must be block aligned");
        DASSERT(Region->Width % 4 == 0 || Region->Width == Width - Region->X,
                "texture copy width must end at a block or mip edge");

        DASSERT(Region->Height % 4 == 0 || Region->Height == Height - Region->Y,
                "texture copy height must end at a block or mip edge");
    }

    if (IsDepthFormat(Format))
        DASSERT(!Region->X && !Region->Y && Region->Width == Width && Region->Height == Height,
                "depth uploads require the entire mip");
}

static rhi_texture_format
TextureCopyFormatGroup(rhi_texture_format Format)
{
    switch (Format) {
    case R8G8B8A8_sRGB: {
        return R8G8B8A8_UNORM;
    } break;

    case B8G8R8A8_sRGB: {
        return B8G8R8A8_UNORM;
    } break;

    case BC1_RGBA_sRGB: {
        return BC1_RGBA_UNORM;
    } break;

    case BC3_sRGB: {
        return BC3_UNORM;
    } break;

    case D32_Float: {
        return R32_Float;
    } break;

    default: {
        return Format;
    } break;
    }
}

static void
ValidateTextureCopy(rhi_texture_format DstFormat, uint32_t DstWidth, uint32_t DstHeight, uint32_t DstMips,
                    rhi_texture_format SrcFormat, uint32_t SrcWidth, uint32_t SrcHeight, uint32_t SrcMips)
{
    rhi_texture_format DstGroup = TextureCopyFormatGroup(DstFormat);
    rhi_texture_format SrcGroup = TextureCopyFormatGroup(SrcFormat);
    DASSERT(DstGroup == SrcGroup, "texture copy formats are incompatible");

    DASSERT(SrcWidth && SrcHeight && DstWidth == SrcWidth && DstHeight == SrcHeight,
            "whole texture copies require matching dimensions");

    DASSERT(SrcMips && DstMips == SrcMips, "whole texture copies require matching mip counts");
}

static void
ValidateTextureDescription(uint32_t Width, uint32_t Height, uint32_t MipLevels, rhi_memory_usage MemoryUsage,
                           rhi_texture_format Format)
{
    DASSERT(Width && Height, "texture dimensions must be nonzero");
    DASSERT(MemoryUsage == MemoryUsage_GpuOnly,
            "textures require MemoryUsage_GpuOnly; use staging buffers for CPU access");

    DASSERT(Format > TextureFormatNone && Format <= D32_Float_S8_UINT, "invalid texture format");

    uint32_t MaxSize = DeviceGetGraphicsLimits().MaxTextureSize;
    DASSERT(!MaxSize || (Width <= MaxSize && Height <= MaxSize), "texture dimensions exceed device profile limits");
    DASSERT(Width <= RHI_MAX_TEXTURE_SIZE && Height <= RHI_MAX_TEXTURE_SIZE, "texture dimensions exceed RHI limits");

    uint32_t MaxMips = 1;

    for (uint32_t Size = MAX(Width, Height); Size > 1; Size >>= 1)
        ++MaxMips;

    DASSERT(MipLevels <= MaxMips, "texture mip count exceeds dimensions");
}

static rhi_heap_kind
TextureHeapKind(rhi_texture_usage Usage)
{
    if (Usage & (TextureUsage_ColorTarget | TextureUsage_DepthStencil))
        return HeapKind_RenderTargets;

    return HeapKind_Textures;
}

static void
ValidateHeapDescription(rhi_heap_kind Kind, uint64_t Size)
{
    DASSERT(Kind == HeapKind_Textures || Kind == HeapKind_RenderTargets, "invalid heap kind");
    DASSERT(Size && Size % RHI_HEAP_ALIGNMENT == 0, "heap size must be a nonzero multiple of RHI_HEAP_ALIGNMENT");
}

static void
ValidateTexturePlacement(rhi_heap_kind Kind, uint64_t HeapSize, uint64_t Offset, rhi_texture_usage Usage,
                         rhi_allocation_info Info)
{
    DASSERT(!(Usage & TextureUsage_Present), "presentable textures cannot be placed");

    rhi_heap_kind UsageKind = TextureHeapKind(Usage);
    DASSERT(UsageKind == Kind, "texture usage does not match heap kind");

    DASSERT(Info.Size && Info.Alignment && !(Info.Alignment & (Info.Alignment - 1)), "invalid allocation info");
    DASSERT(Offset % Info.Alignment == 0, "placed texture offset is misaligned");
    DASSERT(Offset <= HeapSize && Info.Size <= HeapSize - Offset, "placed texture exceeds its heap");
}

static bool
PlacementsOverlap(uint64_t Offset, uint64_t Size, uint64_t OtherOffset, uint64_t OtherSize)
{
    return Offset < OtherOffset + OtherSize && OtherOffset < Offset + Size;
}

static void
ValidateTextureRegionCopy(rhi_texture_format DstFormat, uint32_t DstWidth, uint32_t DstHeight,
                          rhi_texture_format SrcFormat, uint32_t SrcWidth, uint32_t SrcHeight,
                          rhi_texture_rect_copy* Region)
{
    bool Depth = IsDepthFormat(SrcFormat);
    bool Compressed = IsBlockCompressed(SrcFormat);
    DASSERT(DstFormat == SrcFormat && !Depth && !Compressed,
            "texture region copies require matching uncompressed color formats");

    DASSERT(Region->Width && Region->Height && (uint64_t)Region->SrcX + Region->Width <= SrcWidth &&
                (uint64_t)Region->SrcY + Region->Height <= SrcHeight &&
                (uint64_t)Region->DstX + Region->Width <= DstWidth &&
                (uint64_t)Region->DstY + Region->Height <= DstHeight,
            "texture region copy exceeds dimensions");
}

static rhi_raytracing_instance
RhiRaytracingInstance(rhi_acceleration_structure BottomLevel)
{
    rhi_raytracing_instance Instance{};
    Instance.Transform[0][0] = 1;
    Instance.Transform[1][1] = 1;
    Instance.Transform[2][2] = 1;
    Instance.BottomLevel = BottomLevel;
    Instance.Mask = 255;

    return Instance;
}

static uint32_t
RhiRaytracingPrimitiveCount(rhi_raytracing_geometry* Geometry, uint64_t VertexSize, uint64_t IndexSize)
{
    DASSERT(Geometry && Geometry->Vertices && Geometry->VertexCount);
    DASSERT(Geometry->VertexStride >= 12 && !(Geometry->VertexStride % 4) && !(Geometry->VertexOffset % 4));

    uint64_t VertexBytes = (uint64_t)(Geometry->VertexCount - 1) * Geometry->VertexStride + 12;
    DASSERT(Geometry->VertexOffset <= VertexSize && VertexBytes <= VertexSize - Geometry->VertexOffset);

    uint32_t Count = Geometry->Indices ? Geometry->IndexCount : Geometry->VertexCount;
    DASSERT(Count && Count % 3 == 0);

    if (Geometry->Indices) {
        DASSERT(!(Geometry->IndexOffset % 4) && Geometry->IndexOffset <= IndexSize &&
                (uint64_t)Count * 4 <= IndexSize - Geometry->IndexOffset);
    } else {
        DASSERT(!Geometry->IndexOffset && !Geometry->IndexCount);
    }

    return Count / 3;
}

static void
RhiValidateRaytracingInstance(rhi_raytracing_instance* Instance)
{
    DASSERT(Instance && Instance->BottomLevel && Instance->Id < (1u << 24) && Instance->Mask <= 255);

    uint32_t OpacityFlags = RaytracingInstance_ForceOpaque | RaytracingInstance_ForceNonOpaque;
    uint32_t ValidFlags =
        RaytracingInstance_DisableTriangleCull | RaytracingInstance_FrontCounterclockwise | OpacityFlags;

    DASSERT(!(Instance->Flags & ~ValidFlags) && (Instance->Flags & OpacityFlags) != OpacityFlags);

#ifndef NDEBUG
    for (uint32_t Row = 0; Row < 3; ++Row) {
        for (uint32_t Col = 0; Col < 4; ++Col) {
            bool Finite = IsFiniteF32(Instance->Transform[Row][Col]);
            DASSERT(Finite);
        }
    }
#endif
}

static void
RhiValidateComputePipeline(rhi_compute_pipeline_desc* Desc)
{
    DASSERT(Desc && Desc->Shader && Desc->ThreadsX && Desc->ThreadsY && Desc->ThreadsZ);
    DASSERT(Desc->ThreadsX <= 1024 && Desc->ThreadsY <= 1024 && Desc->ThreadsZ <= 64);
    DASSERT((uint64_t)Desc->ThreadsX * Desc->ThreadsY * Desc->ThreadsZ <= 1024);
    DASSERT(!(Desc->BufferMask >> RHI_MAX_COMPUTE_BUFFERS));
}

static rhi_limits
DefaultGameRhiLimits()
{
    rhi_limits Limits{};

    Limits.CmdListsCount = 4;
    Limits.BuffersCount = 256;
    Limits.ConstantBufferViewsCount = 16;
    Limits.TexturesCount = 512;
    Limits.DepthStencilViewsCount = 8;
    Limits.RenderTargetViewsCount = 16;
    Limits.SampledTextureViewsCount = 256;
    Limits.SamplersCount = 8;
    Limits.ShadersCount = 64;
    Limits.GraphicsPipelinesCount = 16;
    Limits.ComputePipelinesCount = 16;
    Limits.AccelerationStructuresCount = RHI_MAX_ACCELERATION_STRUCTURES;

    Limits.MaxDrawCount = 8192;
    Limits.MaxPassCount = 16;

    Limits.FrameConstantSize = 16 << 10;
    Limits.PassConstantSize = 8 << 10;

    Limits.DrawConstantSize = 512;

    return Limits;
}

static uint64_t
ChargeTextureMemory(rhi_texture_format Format, uint32_t Width, uint32_t Height, uint32_t MipLevels)
{
    uint64_t Size = 0;

    for (uint32_t Mip = 0; Mip < MAX(1u, MipLevels); ++Mip) {
        uint64_t MipWidth = MAX(1u, Width >> Mip);
        uint64_t MipHeight = MAX(1u, Height >> Mip);

        if (IsBlockCompressed(Format)) {
            Size += ((MipWidth + 3) / 4) * ((MipHeight + 3) / 4) * TextureFormatBlockBytes(Format);
        } else if (Format == D32_Float_S8_UINT) {
            Size += MipWidth * MipHeight * 8;
        } else {
            Size += MipWidth * MipHeight * TextureCopyBlockBytes(Format);
        }
    }

    MemChargeGpu(Size);

    return Size;
}

static rhi_state* RhiState;

static void
RhiFrameSubmitted()
{
    RhiState->Timing.SubmitAt = GetMonoTimeMicros();
    RhiState->Timing.SubmitWaitUs = RhiState->Timing.PresentWaitUs;
    ++RhiState->Timing.Submitted;
}

static void
RhiReportVsync(uint64_t DisplayedAt, uint64_t RefreshNs, uint64_t DisplayedFrame)
{
    uint64_t VsyncAt = DisplayedAt;
    uint64_t Now = GetMonoTimeMicros();
    if (RefreshNs && VsyncAt > Now)
        VsyncAt -= ((VsyncAt - Now) * 1000 / RefreshNs + 1) * RefreshNs / 1000;

    RhiState->Timing.VsyncAt = VsyncAt;
    RhiState->Timing.RefreshNs = RefreshNs;
    RhiState->Timing.DisplayedFrame = DisplayedFrame;
    RhiState->Timing.DisplayedAt = DisplayedAt;
    RhiState->Timing.DisplayLag = 0;
    RhiState->Timing.VsyncDisplayed = true;
}

static rhi_timing
RhiGetTiming()
{
    rhi_timing Timing = RhiState->Timing;
    if (!Timing.RefreshNs)
        Timing.RefreshNs = WinGetFrameIntervalUs() * 1000;

    return Timing;
}
