static void
RhiSetClearColor(float R, float G, float B)
{
    rhi->ClearColor[0] = R;
    rhi->ClearColor[1] = G;
    rhi->ClearColor[2] = B;
    rhi->ClearColor[3] = 1.0f;
}

static uint32_t
RhiGetSampledTextureIndex(rhi_sampled_texture_view View)
{
    DASSERT(View && View >= rhi->SampledTextureViews && View < rhi->SampledTextureViews + rhi->Limits.SampledTextureViewsCount);

    return (uint32_t)(View - rhi->SampledTextureViews);
}

static uint32_t
RhiGetSamplerIndex(rhi_sampler Sampler)
{
    DASSERT(Sampler && Sampler >= rhi->Samplers && Sampler < rhi->Samplers + rhi->Limits.SamplersCount);

    return (uint32_t)(Sampler - rhi->Samplers);
}

static rhi_texture_info
RhiGetRenderInfo()
{
    device_display Display = DeviceGetDisplay();
    if (Display.Width)
        return rhi_texture_info{Display.Width, Display.Height, B8G8R8A8_sRGB};

    return RhiGetOutputInfo();
}

static uint64_t
RhiGetTextureCopyBufferSize(rhi_texture_format Format, uint32_t Width, uint32_t Height)
{
    return (uint64_t)RhiGetTextureCopyRowPitch(Format, Width) * TextureCopyRows(Format, Height);
}

static const char*
RhiShaderFileExtension()
{
    return RHI_SHADER_STRING(RHI_SHADER_EXTENSION);
}

static rhi_shader
RhiLoadShaderFile(alloc* Scratch, const char* Path, rhi_shader_stage Stage)
{
    uint8_t* SavedAt = Scratch->At;
    byteview Bytes{};
    ASSERT_ALWAYS(AssetRead(Scratch, Path, 4, &Bytes), "could not read shader %s", Path);

    rhi_shader Shader = RhiCreateShader(Stage, Bytes);
    Scratch->At = SavedAt;

    return Shader;
}

struct rhi_target
{
    rhi_texture              Texture;
    rhi_render_target_view   Color;
    rhi_depth_stencil_view   Depth;
    rhi_sampled_texture_view Sampled;
};

static rhi_target
RhiCreateTarget(const char* Name, uint32_t Width, uint32_t Height, rhi_texture_format Format, rhi_texture_usage Usage)
{
    DASSERT(Usage & (TextureUsage_ColorTarget | TextureUsage_DepthStencil));

    bool Depth = IsDepthFormat(Format);
    DASSERT(Depth == ((Usage & TextureUsage_DepthStencil) != 0));
    DASSERT(!(Usage & TextureUsage_ColorTarget) || !Depth);

    rhi_target Target{};
    Target.Texture = RhiCreateTexture(Name, Width, Height, 1, MemoryUsage_GpuOnly, Usage, Format);

    if (Usage & TextureUsage_ColorTarget)
        Target.Color = RhiCreateRenderTargetView(Name, Target.Texture, TextureFormatNone);

    if (Usage & TextureUsage_DepthStencil)
        Target.Depth = RhiCreateDepthStencilView(Name, Target.Texture, TextureFormatNone);

    if (Usage & TextureUsage_ShaderSampled)
        Target.Sampled = RhiCreateSampledTextureView(Name, Target.Texture, TextureFormatNone);

    return Target;
}

static void
RhiDestroyTarget(rhi_target* Target)
{
    if (Target->Sampled)
        RhiDestroySampledTextureView(Target->Sampled);

    if (Target->Color)
        RhiDestroyRenderTargetView(Target->Color);

    if (Target->Depth)
        RhiDestroyDepthStencilView(Target->Depth);

    if (Target->Texture)
        RhiDestroyTexture(Target->Texture);

    *Target = rhi_target{};
}

struct rhi_texture_mip
{
    const uint8_t* Data;
    uint64_t       Size;
    uint32_t       RowPitch;
};

struct rhi_texture_upload
{
    rhi_buffer         Staging;
    rhi_texture_format Format;
    uint32_t           Width;
    uint32_t           Height;
    uint32_t           MipCount;
    uint32_t           Offsets[32];
    uint32_t           RowPitches[32];
};

static rhi_texture_upload
RhiPrepareTextureUpload(const char* Name, rhi_texture_format Format, uint32_t Width, uint32_t Height,
                        rhi_texture_mip* Mips, uint32_t MipCount)
{
    ValidateTextureDescription(Width, Height, MipCount, MemoryUsage_GpuOnly, Format);
    DASSERT(Mips && MipCount && MipCount <= 32);

    rhi_texture_upload Upload{};
    Upload.Format = Format;
    Upload.Width = Width;
    Upload.Height = Height;
    Upload.MipCount = MipCount;

    uint64_t Alignment = MAX(RhiGetOptimalBufferCopyOffsetAlignment(), (uint64_t)16);
    uint64_t Size = 0;

    for (uint32_t Mip = 0; Mip < MipCount; ++Mip) {
        uint32_t W = MAX(1u, Width >> Mip);
        uint32_t H = MAX(1u, Height >> Mip);
        uint32_t RowBytes = TextureCopyRowBytes(Format, W);
        uint32_t Rows = TextureCopyRows(Format, H);
        uint32_t SourcePitch = Mips[Mip].RowPitch ? Mips[Mip].RowPitch : RowBytes;
        DASSERT(Mips[Mip].Data && SourcePitch >= RowBytes);
        DASSERT(Mips[Mip].Size >= (uint64_t)SourcePitch * (Rows - 1) + RowBytes);

        Size = ALIGN_UP(Size, Alignment);
        DASSERT(Size <= UINT32_MAX);

        Upload.Offsets[Mip] = (uint32_t)Size;
        Upload.RowPitches[Mip] = RhiGetTextureCopyRowPitch(Format, W);
        Size += (uint64_t)Upload.RowPitches[Mip] * Rows;
    }

    DASSERT(Size <= UINT32_MAX);

    Upload.Staging = RhiCreateBuffer(Name, Size, BufferUsage_CopySrc, MemoryUsage_CpuToGpu);

    uint8_t* Destination = RhiMapBuffer(Upload.Staging);
    memset(Destination, 0, Size);

    for (uint32_t Mip = 0; Mip < MipCount; ++Mip) {
        uint32_t RowBytes = TextureCopyRowBytes(Format, MAX(1u, Width >> Mip));
        uint32_t Rows = TextureCopyRows(Format, MAX(1u, Height >> Mip));
        uint32_t SourcePitch = Mips[Mip].RowPitch ? Mips[Mip].RowPitch : RowBytes;

        for (uint32_t Y = 0; Y < Rows; ++Y)
            memcpy(Destination + Upload.Offsets[Mip] + (uint64_t)Y * Upload.RowPitches[Mip],
                   Mips[Mip].Data + (uint64_t)Y * SourcePitch, RowBytes);
    }

    RhiUnmapBuffer(Upload.Staging);
    RhiBufferMarkWritten(Upload.Staging, 0, (uint32_t)Size);

    return Upload;
}

static void
RhiCmdUploadTextureRegions(rhi_cmdlist Cmd, rhi_texture Texture, rhi_buffer Staging,
                           rhi_texture_copy_region* Regions, uint32_t RegionCount, rhi_texture_state FinalState)
{
    if (!RegionCount)
        return;

    DASSERT(Regions);

    RhiCmdTransitionTexture(Cmd, Texture, TextureState_TransferDst);
    RhiCmdCopyTextureRegions(Cmd, Texture, Staging, Regions, RegionCount);
    RhiCmdTransitionTexture(Cmd, Texture, FinalState);
}

static void
RhiCmdUploadTexture(rhi_cmdlist Cmd, rhi_texture Texture, rhi_texture_upload* Upload,
                    rhi_texture_state FinalState)
{
    rhi_texture_info Info = RhiGetTextureInfo(Texture);
    DASSERT(Info.Width == Upload->Width && Info.Height == Upload->Height && Info.Format == Upload->Format);
    DASSERT(Upload->Staging && Upload->MipCount);
    DASSERT(Upload->MipCount <= 32);

    rhi_texture_copy_region Regions[32]{};

    for (uint32_t Mip = 0; Mip < Upload->MipCount; ++Mip)
        Regions[Mip] = rhi_texture_copy_region{Mip,
                                               0,
                                               0,
                                               MAX(1u, Info.Width >> Mip),
                                               MAX(1u, Info.Height >> Mip),
                                               Upload->Offsets[Mip],
                                               Upload->RowPitches[Mip]};

    RhiCmdUploadTextureRegions(Cmd, Texture, Upload->Staging, Regions, Upload->MipCount, FinalState);
}

static void
RhiDestroyTextureUpload(rhi_texture_upload* Upload)
{
    if (Upload->Staging)
        RhiDestroyBuffer(Upload->Staging);

    *Upload = rhi_texture_upload{};
}
