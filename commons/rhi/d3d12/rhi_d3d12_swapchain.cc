#define D3D12_SWAPCHAIN_BUFFER_COUNT 3
#define D3D12_SWAPCHAIN_FLAGS DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT
#define FRAME_LATENCY_WAIT_TIMEOUT_MS 100

static void
CreateOrResizeSwapchain(alloc* Scratch)
{
    if (!rhi->Swapchain) {
        WinOpen();
    }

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

    rhi->Flags &= ~State_SwapchainUsable;

    DXGI_FORMAT Format = DXGI_FORMAT_B8G8R8A8_UNORM;

    if (rhi->Swapchain) {
        D3D12WaitForValue(&rhi->GraphicsQueue, D3D12SubmitSignal(&rhi->GraphicsQueue));

        for (uint32_t i = 0; i < rhi->SwapChainCount; ++i) {
            if (rhi->SwapChainTextures[i].Resource)
                rhi->SwapChainTextures[i].Resource->Release();

            memset(&rhi->SwapChainTextures[i], 0, sizeof(rhi->SwapChainTextures[i]));
            memset(&rhi->SwapChainViews[i], 0, sizeof(rhi->SwapChainViews[i]));
        }

        rhi->SwapChainCount = 0;

        D3D12_CHECK(rhi->Swapchain->ResizeBuffers(0, Width, Height, Format, D3D12_SWAPCHAIN_FLAGS));
    } else {
        DXGI_SWAP_CHAIN_DESC1 SwapchainDesc{};
        SwapchainDesc.Width = Width;
        SwapchainDesc.Height = Height;
        SwapchainDesc.Format = Format;
        SwapchainDesc.Stereo = FALSE;
        SwapchainDesc.SampleDesc.Count = 1;
        SwapchainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        SwapchainDesc.BufferCount = D3D12_SWAPCHAIN_BUFFER_COUNT;
        SwapchainDesc.Scaling = DXGI_SCALING_STRETCH;
        SwapchainDesc.SwapEffect = rhi->PreserveOutput ? DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL : DXGI_SWAP_EFFECT_FLIP_DISCARD;
        SwapchainDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        SwapchainDesc.Flags = D3D12_SWAPCHAIN_FLAGS;

        IDXGISwapChain1* Swapchain1 = nullptr;
        D3D12_CHECK(rhi->Factory->CreateSwapChainForHwnd(rhi->GraphicsQueue.Queue, Win32->Window, &SwapchainDesc, nullptr,
                                                         nullptr, &Swapchain1));

        D3D12_CHECK(Swapchain1->QueryInterface(IID_IDXGISwapChain3, (void**)&rhi->Swapchain));
        Swapchain1->Release();

        D3D12_CHECK(rhi->Swapchain->SetMaximumFrameLatency(1));
        rhi->FrameLatencyWaitable = rhi->Swapchain->GetFrameLatencyWaitableObject();
        rhi->FrameLatencyWaitPending = true;

        HMODULE Dwm = LoadLibraryW(L"dwmapi.dll");
        if (Dwm) {
            rhi->DwmGetCompositionTimingInfo =
                (dwm_get_composition_timing_info)(void*)GetProcAddress(Dwm, "DwmGetCompositionTimingInfo");
        }
    }

    D3D12_CHECK(rhi->Swapchain->SetColorSpace1(DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709));

    rhi->SwapChainCount = D3D12_SWAPCHAIN_BUFFER_COUNT;
    rhi->SwapChainIndex = rhi->Swapchain->GetCurrentBackBufferIndex();
    memset(rhi->SwapChainPresented, 0, sizeof(rhi->SwapChainPresented));

    uint32_t RtvBase = rhi->Limits.RenderTargetViewsCount;

    for (uint32_t i = 0; i < rhi->SwapChainCount; ++i) {
        rhi_texture_data* Texture = &rhi->SwapChainTextures[i];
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

        D3D12_CHECK(rhi->Swapchain->GetBuffer(i, IID_ID3D12Resource, (void**)&Texture->Resource));

        rhi_texture_view_data* View = &rhi->SwapChainViews[i];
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
        rhi->Dev->CreateRenderTargetView(Texture->Resource, &Rtv, View->Cpu);
    }

    rhi->Flags |= State_SwapchainUsable;

    Scratch->At = ScratchMark;
}

static rhi_render_target_view
RhiGetBackbufferView()
{
    return &rhi->SwapChainViews[rhi->SwapChainIndex];
}

static uint32_t
RhiGetOutputAge()
{
    DASSERT(rhi->Flags & State_FrameRecording);

    if (!(rhi->Flags & State_SwapchainUsable))
        return 0;

    uint64_t Presented = rhi->SwapChainPresented[rhi->SwapChainIndex];
    if (!Presented)
        return 0;

    return (uint32_t)(rhi->FrameMarkerIndex - Presented);
}

static void
RhiSetPresentRects(rhi_rect* Rects, uint32_t Count)
{
    DASSERT((rhi->Flags & State_FrameRecording) && Count <= RHI_MAX_PRESENT_RECTS);

    rhi->PresentRectCount = rhi->PreserveOutput ? Count : 0;
    for (uint32_t i = 0; i < rhi->PresentRectCount; ++i) {
        rhi->PresentRects[i] = RECT{(LONG)Rects[i].X, (LONG)Rects[i].Y, (LONG)(Rects[i].X + Rects[i].Width),
                                    (LONG)(Rects[i].Y + Rects[i].Height)};
    }
}

static void
RhiTriggerSwapchainRecreate()
{
    rhi->Flags |= State_RecreateSwapchain;
}
