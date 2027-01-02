static void
D3D12ReadCompositionTiming()
{
    if (!RhiState->DwmGetCompositionTimingInfo)
        return;

    DWM_TIMING_INFO Info{};
    Info.cbSize = sizeof(Info);
    if (FAILED(RhiState->DwmGetCompositionTimingInfo(nullptr, &Info)))
        return;

    if (Info.rateRefresh.uiNumerator && Info.rateRefresh.uiDenominator) {
        RhiState->Timing.RefreshNs = (uint64_t)Info.rateRefresh.uiDenominator * 1'000'000'000ull / Info.rateRefresh.uiNumerator;
    } else if (Info.qpcRefreshPeriod) {
        RhiState->Timing.RefreshNs = TicksTo(Info.qpcRefreshPeriod, 1'000'000'000ull);
    }

    if (!Info.qpcVBlank)
        return;

    uint64_t At = TicksTo(Info.qpcVBlank, 1'000'000ull);
    if (At <= GetMonoTimeMicros()) {
        RhiState->Timing.VsyncAt = At;
        RhiState->Timing.VsyncDisplayed = true;
    }
}

static void
D3D12FrameAcquire(alloc* Scratch)
{
    RhiState->Timing.PresentWaitUs = 0;
    if (RhiState->FrameLatencyWaitPending) {
        uint64_t End = 0;
        DWORD Wait = WaitForSingleObjectEx(RhiState->FrameLatencyWaitable, 0, FALSE);
        if (Wait == WAIT_TIMEOUT) {
            uint64_t Start = GetMonoTimeMicros();
            Wait = WaitForSingleObjectEx(RhiState->FrameLatencyWaitable, FRAME_LATENCY_WAIT_TIMEOUT_MS, FALSE);
            End = GetMonoTimeMicros();
            RhiState->Timing.PresentWaitUs = End - Start;
        }

        if (Wait == WAIT_OBJECT_0 && End && !RhiState->DwmGetCompositionTimingInfo) {
            RhiState->Timing.VsyncAt = End;
            RhiState->Timing.VsyncDisplayed = false;
        }

        if (Wait == WAIT_OBJECT_0 && (End || RhiState->DwmGetCompositionTimingInfo))
            RhiState->Timing.DisplayedFrame = RhiState->FrameLatencyFrame;

        RhiState->FrameLatencyWaitPending = false;
    }

    D3D12ReadCompositionTiming();

    uint32_t Width;
    uint32_t Height;
    WinGetSize(&Width, &Height);
    bool Resized = RhiState->SwapChainTextures[0].Width != Width || RhiState->SwapChainTextures[0].Height != Height;

    if ((RhiState->Flags & State_RecreateSwapchain) || !RhiState->Swapchain || Resized) {
        CreateOrResizeSwapchain(Scratch);
        RhiState->Flags &= ~State_RecreateSwapchain;
    }

    if (RhiState->Flags & State_SwapchainUsable)
        RhiState->SwapChainIndex = RhiState->Swapchain->GetCurrentBackBufferIndex();
}

static void
D3D12SetSwapchainBackground()
{
    float Encoded[3];
    for (uint32_t i = 0; i < COUNT(Encoded); ++i) {
        float Linear = RhiState->ClearColor[i];
        Encoded[i] = Linear <= 0.0031308f ? Linear * 12.92f : 1.055f * powf(Linear, 1.0f / 2.4f) - 0.055f;
    }

    DXGI_RGBA Color{Encoded[0], Encoded[1], Encoded[2], 1.0f};
    D3D12_CHECK(RhiState->Swapchain->SetBackgroundColor(&Color));
}

static void
D3D12FramePresent()
{
    if (!(RhiState->Flags & State_SwapchainUsable))
        return;

    D3D12SetSwapchainBackground();

    DXGI_PRESENT_PARAMETERS Parameters{};
    Parameters.DirtyRectsCount = RhiState->PresentRectCount;
    Parameters.pDirtyRects = RhiState->PresentRectCount ? RhiState->PresentRects : nullptr;
    RhiState->PresentRectCount = 0;

    WaitForSingleObjectEx(RhiState->FrameLatencyWaitable, 0, FALSE);

    HRESULT PresentResult = RhiState->Swapchain->Present1(1, 0, &Parameters);
    if (PresentResult == DXGI_STATUS_OCCLUDED || FAILED(PresentResult)) {
        RhiState->Flags |= State_RecreateSwapchain;
    } else {
        RhiState->FrameLatencyWaitPending = true;
        if (RhiState->PreserveOutput)
            RhiState->SwapChainPresented[RhiState->SwapChainIndex] = RhiState->FrameMarkerIndex;
    }

    RhiState->FrameLatencyFrame = RhiState->Timing.Submitted + 1;
}
