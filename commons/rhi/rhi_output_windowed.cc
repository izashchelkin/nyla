static rhi_render_target_view
RhiGetOutputView()
{
    DASSERT(RhiState->Flags & State_FrameRecording);

    return (RhiState->Flags & State_SwapchainUsable) ? RhiGetBackbufferView() : nullptr;
}

static rhi_texture_info
RhiGetOutputInfo()
{
    if (RhiState->Flags & State_SwapchainUsable)
        return RhiGetTextureInfo(RhiGetTextureFromRender(RhiGetBackbufferView()));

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
    if (!(RhiState->Flags & State_SwapchainUsable))
        return;

    rhi_texture Backbuffer = RhiGetTextureFromRender(RhiGetBackbufferView());
    if (Texture != Backbuffer)
        RhiCmdBlitOutput(Cmd, Backbuffer, Texture);

    RhiCmdTransitionTexture(Cmd, Backbuffer, RHI_PRESENT_STATE);
}
