static void
RhiPassBegin(const char*, rhi_render_target_view* Rtvs, uint64_t RtvsCount, rhi_depth_stencil_view Dsv,
             rhi_pass_flags Flags)
{
    rhi_cmdlist_data* Cmd = RhiState->GraphicsQueue.Cmd;

    DASSERT(RtvsCount <= RHI_MAX_RENDER_TARGETS);

    D3D12_CPU_DESCRIPTOR_HANDLE RtvHandles[RHI_MAX_RENDER_TARGETS]{};

    for (uint64_t i = 0; i < RtvsCount; ++i) {
        RtvHandles[i] = Rtvs[i]->Cpu;
        D3D12InitializePlacedTexture(Cmd, Rtvs[i]->Texture);
    }

    D3D12_CPU_DESCRIPTOR_HANDLE DsvHandle{};

    if (Dsv) {
        DsvHandle = Dsv->Cpu;
        D3D12InitializePlacedTexture(Cmd, Dsv->Texture);
    }

    Cmd->List->OMSetRenderTargets((UINT)RtvsCount, RtvsCount ? RtvHandles : nullptr, FALSE, Dsv ? &DsvHandle : nullptr);
    Cmd->PassTarget = RtvHandles[0];

    if (Flags & Pass_ClearColor) {
        for (uint64_t i = 0; i < RtvsCount; ++i)
            Cmd->List->ClearRenderTargetView(RtvHandles[i], RhiState->ClearColor, 0, nullptr);
    }

    if (Dsv && (Flags & Pass_ClearDepth)) {
        Cmd->List->ClearDepthStencilView(DsvHandle,
                                         Dsv->Texture->Format == D32_Float_S8_UINT
                                             ? (D3D12_CLEAR_FLAGS)(D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL)
                                             : D3D12_CLEAR_FLAG_DEPTH,
                                         1.0f, 0, 0, nullptr);
    }

    rhi_texture_data* RenderTarget = nullptr;

    if (RtvsCount > 0)
        RenderTarget = Rtvs[0]->Texture;
    else if (Dsv)
        RenderTarget = Dsv->Texture;

    DASSERT(RenderTarget);

    D3D12_VIEWPORT Viewport{};
    Viewport.TopLeftX = 0.0f;
    Viewport.TopLeftY = 0.0f;
    Viewport.Width = (float)RenderTarget->Width;
    Viewport.Height = (float)RenderTarget->Height;
    Viewport.MinDepth = 0.0f;
    Viewport.MaxDepth = 1.0f;
    Cmd->List->RSSetViewports(1, &Viewport);

    D3D12_RECT Scissor{};
    Scissor.left = 0;
    Scissor.top = 0;
    Scissor.right = (LONG)RenderTarget->Width;
    Scissor.bottom = (LONG)RenderTarget->Height;
    Cmd->List->RSSetScissorRects(1, &Scissor);

    Cmd->InPass = true;
}

static void
RhiCmdSetScissor(rhi_cmdlist Cmd, rhi_rect* Rect)
{
    DASSERT(Cmd->InPass);

    D3D12_RECT Scissor{(LONG)Rect->X, (LONG)Rect->Y, (LONG)(Rect->X + Rect->Width), (LONG)(Rect->Y + Rect->Height)};
    Cmd->List->RSSetScissorRects(1, &Scissor);
}

static void
RhiCmdClearRect(rhi_cmdlist Cmd, rhi_rect* Rect)
{
    DASSERT(Cmd->InPass && Cmd->PassTarget.ptr);

    D3D12_RECT Clear{(LONG)Rect->X, (LONG)Rect->Y, (LONG)(Rect->X + Rect->Width), (LONG)(Rect->Y + Rect->Height)};
    Cmd->List->ClearRenderTargetView(Cmd->PassTarget, RhiState->ClearColor, 1, &Clear);
}

static void
RhiPassEnd()
{
    rhi_cmdlist_data* Cmd = RhiState->GraphicsQueue.Cmd;

    Cmd->PassConstantHead += CbvOffset(RhiState->Limits.PassConstantSize);
    Cmd->InPass = false;
}
