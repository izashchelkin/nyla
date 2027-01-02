#define D3D12_SWAPCHAIN_BUFFER_COUNT 3
#define D3D12_SWAPCHAIN_FLAGS DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT
#define FRAME_LATENCY_WAIT_TIMEOUT_MS 100

static void
CreateOrResizeSwapchain(alloc* Scratch)
{
    if (!WinState->Opened)
        WinOpen();

    uint8_t* ScratchMark = Scratch->At;

    uint32_t Width = 0;
    uint32_t Height = 0;
    WinGetSize(&Width, &Height);

    if (Width == 0) {
        Scratch->At = ScratchMark;
        return;
    }

    if (Height == 0) {
        Scratch->At = ScratchMark;
        return;
    }

    RhiState->Flags &= ~State_SwapchainUsable;

    DXGI_FORMAT Format = DXGI_FORMAT_B8G8R8A8_UNORM;

    if (RhiState->Swapchain) {
        D3D12WaitForValue(&RhiState->GraphicsQueue, D3D12SubmitSignal(&RhiState->GraphicsQueue));

        for (uint32_t i = 0; i < RhiState->SwapChainCount; ++i) {
            if (RhiState->SwapChainTextures[i].Resource)
                RhiState->SwapChainTextures[i].Resource->Release();

            memset(&RhiState->SwapChainTextures[i], 0, sizeof(RhiState->SwapChainTextures[i]));
            memset(&RhiState->SwapChainViews[i], 0, sizeof(RhiState->SwapChainViews[i]));
        }

        RhiState->SwapChainCount = 0;

        D3D12_CHECK(RhiState->Swapchain->ResizeBuffers(0, Width, Height, Format, D3D12_SWAPCHAIN_FLAGS));
    } else {
        DXGI_SWAP_CHAIN_DESC1 SwapchainDesc{};
        SwapchainDesc.Width = Width;
        SwapchainDesc.Height = Height;
        SwapchainDesc.Format = Format;
        SwapchainDesc.Stereo = FALSE;
        SwapchainDesc.SampleDesc.Count = 1;
        SwapchainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        SwapchainDesc.BufferCount = D3D12_SWAPCHAIN_BUFFER_COUNT;
        SwapchainDesc.Scaling = DXGI_SCALING_NONE;
        SwapchainDesc.SwapEffect = RhiState->PreserveOutput ? DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL : DXGI_SWAP_EFFECT_FLIP_DISCARD;
        SwapchainDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        SwapchainDesc.Flags = D3D12_SWAPCHAIN_FLAGS;

        IDXGISwapChain1* Swapchain1 = nullptr;
        D3D12_CHECK(RhiState->Factory->CreateSwapChainForHwnd(RhiState->GraphicsQueue.Queue, WinState->Window, &SwapchainDesc, nullptr,
                                                              nullptr, &Swapchain1));

        D3D12_CHECK(Swapchain1->QueryInterface(IID_IDXGISwapChain3, (void**)&RhiState->Swapchain));
        Swapchain1->Release();

        D3D12_CHECK(RhiState->Swapchain->SetMaximumFrameLatency(1));
        RhiState->FrameLatencyWaitable = RhiState->Swapchain->GetFrameLatencyWaitableObject();

        HMODULE Dwm = LoadLibraryW(L"dwmapi.dll");
        if (Dwm) {
            RhiState->DwmGetCompositionTimingInfo =
                (dwm_get_composition_timing_info)(void*)GetProcAddress(Dwm, "DwmGetCompositionTimingInfo");
        }
    }

    D3D12_CHECK(RhiState->Swapchain->SetColorSpace1(DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709));

    RhiState->SwapChainCount = D3D12_SWAPCHAIN_BUFFER_COUNT;
    RhiState->SwapChainIndex = RhiState->Swapchain->GetCurrentBackBufferIndex();
    memset(RhiState->SwapChainPresented, 0, sizeof(RhiState->SwapChainPresented));

    uint32_t RtvBase = RhiState->Limits.RenderTargetViewsCount;

    for (uint32_t i = 0; i < RhiState->SwapChainCount; ++i) {
        rhi_texture_data* Texture = &RhiState->SwapChainTextures[i];
        memset(Texture, 0, sizeof(*Texture));
        Texture->Flags = D3D12Flag_Used;
        Texture->Width = Width;
        Texture->Height = Height;
        Texture->MipLevels = 1;
        Texture->Format = B8G8R8A8_sRGB;
        Texture->DxgiFormat = Format;
        Texture->Usage = (rhi_texture_usage)(TextureUsage_ColorTarget | TextureUsage_TransferDst);
        Texture->State = TextureState_Present;
        Texture->ResourceState = D3D12_RESOURCE_STATE_COMMON;
        Texture->OwnsResource = false;

        D3D12_CHECK(RhiState->Swapchain->GetBuffer(i, IID_ID3D12Resource, (void**)&Texture->Resource));

        rhi_texture_view_data* View = &RhiState->SwapChainViews[i];
        memset(View, 0, sizeof(*View));
        View->Flags = D3D12Flag_Used;
        View->Texture = Texture;
        View->Format = B8G8R8A8_sRGB;
        View->DxgiFormat = Format;
        View->Index = RtvBase + i;
        View->Cpu = RtvHandle(View->Index);

        D3D12_RENDER_TARGET_VIEW_DESC Rtv{};
        Rtv.Format = ConvertTextureFormatIntoDxgiFormat(B8G8R8A8_sRGB);
        Rtv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        RhiState->Dev->CreateRenderTargetView(Texture->Resource, &Rtv, View->Cpu);
    }

    RhiState->Flags |= State_SwapchainUsable;

    Scratch->At = ScratchMark;
}

static rhi_render_target_view
RhiGetBackbufferView()
{
    return &RhiState->SwapChainViews[RhiState->SwapChainIndex];
}

static uint32_t
RhiGetOutputAge()
{
    DASSERT(RhiState->Flags & State_FrameRecording);

    if (!(RhiState->Flags & State_SwapchainUsable))
        return 0;

    uint64_t Presented = RhiState->SwapChainPresented[RhiState->SwapChainIndex];
    if (!Presented)
        return 0;

    return (uint32_t)(RhiState->FrameMarkerIndex - Presented);
}

static void
RhiSetPresentRects(rhi_rect* Rects, uint32_t Count)
{
    DASSERT((RhiState->Flags & State_FrameRecording) && Count <= RHI_MAX_PRESENT_RECTS);

    RhiState->PresentRectCount = RhiState->PreserveOutput ? Count : 0;
    for (uint32_t i = 0; i < RhiState->PresentRectCount; ++i) {
        RhiState->PresentRects[i] = RECT{(LONG)Rects[i].X, (LONG)Rects[i].Y, (LONG)(Rects[i].X + Rects[i].Width),
                                         (LONG)(Rects[i].Y + Rects[i].Height)};
    }
}

static void
RhiTriggerSwapchainRecreate()
{
    RhiState->Flags |= State_RecreateSwapchain;
}
