static void
RhiCmdBlitOutput(rhi_cmdlist Cmd, rhi_texture Destination, rhi_texture Source)
{
    DASSERT(Cmd && Destination && Source && Destination != Source);
    DASSERT((RhiState->Flags & State_FrameRecording) && Cmd == RhiState->GraphicsQueue.Cmd);

    rhi_texture_info Dst = RhiGetTextureInfo(Destination);
    rhi_texture_info Src = RhiGetTextureInfo(Source);
#if defined(RHI_SCALED_OUTPUT)
    uint32_t Scale = MIN(Dst.Width / Src.Width, Dst.Height / Src.Height);
    if (Scale > 1) {
        RhiCmdTransitionTexture(Cmd, Source, TextureState_ShaderRead);
        RhiCmdTransitionTexture(Cmd, Destination, TextureState_ColorTarget);
        RhiCmdScaleTexture(Cmd, Destination, Source, Scale);

        return;
    }
#endif

    rhi_texture_rect_copy Region{0, 0, 0, 0, MIN(Dst.Width, Src.Width), MIN(Dst.Height, Src.Height)};
    ValidateTextureRegionCopy(Dst.Format, Dst.Width, Dst.Height, Src.Format, Src.Width, Src.Height, &Region);

    RhiCmdTransitionTexture(Cmd, Source, TextureState_TransferSrc);
    RhiCmdTransitionTexture(Cmd, Destination, TextureState_TransferDst);
    RhiCmdCopyTextureRegion(Cmd, Destination, Source, &Region);
}
