enum image_format
{
    ImageFormat_RGBA8,
    ImageFormat_BGRA8,
};

struct image_view
{
    const uint8_t* Pixels;
    uint32_t       Width;
    uint32_t       Height;
    uint64_t       RowPitch;
    image_format   Format;
};

static void
DebugImageWriteLe32(uint8_t* Bytes, uint32_t Value)
{
    for (uint32_t i = 0; i < 4; ++i)
        Bytes[i] = (uint8_t)(Value >> (i * 8));
}

static bool
DebugWriteBmp(const char* Path, image_view* Image)
{
    if (!Path || !Image)
        return false;

    if (!Image->Pixels)
        return false;

    if (!Image->Width || !Image->Height)
        return false;

    if (Image->Width > INT32_MAX || Image->Height > INT32_MAX)
        return false;

    if (Image->Format != ImageFormat_RGBA8 && Image->Format != ImageFormat_BGRA8)
        return false;

    uint64_t SourceRowSize = (uint64_t)Image->Width * 4;
    uint64_t RowSize = ((uint64_t)Image->Width * 3 + 3) & ~3ull;
    uint64_t DataSize = RowSize * Image->Height;

    if (Image->RowPitch < SourceRowSize)
        return false;

    if (DataSize > UINT32_MAX - 54u)
        return false;

    if (SourceRowSize > SIZE_MAX)
        return false;

    if (Image->Height > 1 && Image->RowPitch > (SIZE_MAX - SourceRowSize) / (Image->Height - 1))
        return false;

    FILE* File = fopen(Path, "wb");
    if (!File)
        return false;

    uint8_t Header[54];
    memset(Header, 0, sizeof(Header));
    Header[0] = 'B';
    Header[1] = 'M';
    DebugImageWriteLe32(Header + 2, (uint32_t)DataSize + 54);
    DebugImageWriteLe32(Header + 10, 54);
    DebugImageWriteLe32(Header + 14, 40);
    DebugImageWriteLe32(Header + 18, Image->Width);
    DebugImageWriteLe32(Header + 22, Image->Height);
    Header[26] = 1;
    Header[28] = 24;
    DebugImageWriteLe32(Header + 34, (uint32_t)DataSize);

    bool Success = fwrite(Header, 1, sizeof(Header), File) == sizeof(Header);
    uint32_t Red = Image->Format == ImageFormat_BGRA8 ? 2 : 0;
    uint32_t Blue = Image->Format == ImageFormat_BGRA8 ? 0 : 2;
    uint8_t Pixels[256 * 3];
    uint8_t Padding[3] = {0, 0, 0};
    uint32_t PaddingSize = (uint32_t)(RowSize - (uint64_t)Image->Width * 3);

    for (uint32_t y = Image->Height; y && Success; --y) {
        const uint8_t* Source = Image->Pixels + (uint64_t)(y - 1) * Image->RowPitch;

        for (uint32_t x = 0; x < Image->Width && Success;) {
            uint32_t Count = Image->Width - x;
            if (Count > sizeof(Pixels) / 3)
                Count = sizeof(Pixels) / 3;

            for (uint32_t i = 0; i < Count; ++i) {
                const uint8_t* Pixel = Source + ((uint64_t)x + i) * 4;
                Pixels[i * 3 + 0] = Pixel[Blue];
                Pixels[i * 3 + 1] = Pixel[1];
                Pixels[i * 3 + 2] = Pixel[Red];
            }

            size_t Size = (size_t)Count * 3;
            Success = fwrite(Pixels, 1, Size, File) == Size;
            x += Count;
        }

        if (Success && PaddingSize)
            Success = fwrite(Padding, 1, PaddingSize, File) == PaddingSize;
    }

    Success = fclose(File) == 0 && Success;
    if (!Success)
        remove(Path);

    return Success;
}

#if defined(INCLUDE_RHI) && defined(NYLA_HEADLESS)
static bool
DebugCaptureBmp(alloc* Scratch, const char* Path, void (*Render)(rhi_cmdlist, rhi_render_target_view, rhi_texture))
{
    rhi_texture_info Info = RhiGetOutputInfo();
    rhi_target Target = RhiCreateTarget("Capture", Info.Width, Info.Height, Info.Format,
                                        (rhi_texture_usage)(TextureUsage_ColorTarget | TextureUsage_TransferSrc));
    uint64_t Size = RhiGetTextureCopyBufferSize(Info.Format, Info.Width, Info.Height);
    rhi_buffer Readback = RhiCreateBuffer("CaptureReadback", Size, BufferUsage_CopyDst, MemoryUsage_GpuToCpu);

    rhi_cmdlist Cmd = RhiFrameBegin(Scratch);
    Render(Cmd, Target.Color, Target.Texture);
    RhiCmdTransitionTexture(Cmd, Target.Texture, TextureState_TransferSrc);
    RhiCmdCopyTextureToBuffer(Cmd, Target.Texture, 0, Readback, 0);
    RhiFrameEnd(Scratch);
    RhiWaitCmdList(Cmd);

    image_view Image{RhiMapBuffer(Readback), Info.Width, Info.Height,
                     RhiGetTextureCopyRowPitch(Info.Format, Info.Width), ImageFormat_BGRA8};
    return DebugWriteBmp(Path, &Image);
}
#endif
