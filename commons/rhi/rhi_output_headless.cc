static rhi_render_target_view
RhiGetOutputView()
{
    DASSERT(RhiState->Flags & State_FrameRecording);

    return nullptr;
}

static rhi_texture_info
RhiGetOutputInfo()
{
    uint32_t Width;
    uint32_t Height;
    WinGetSize(&Width, &Height);

    rhi_texture_info Info{};
    Info.Width = Width;
    Info.Height = Height;
    Info.Format = B8G8R8A8_sRGB;

    return Info;
}

static void
RhiCmdPresent(rhi_cmdlist Cmd, rhi_texture Texture)
{
    DASSERT((RhiState->Flags & State_FrameRecording) && Cmd && Texture);
}

static uint32_t
RhiGetOutputAge()
{
    DASSERT(RhiState->Flags & State_FrameRecording);

    return 0;
}

static void
RhiSetPresentRects(rhi_rect* Rects, uint32_t Count)
{
    DASSERT((RhiState->Flags & State_FrameRecording) && (Rects || !Count) && Count <= RHI_MAX_PRESENT_RECTS);
}
