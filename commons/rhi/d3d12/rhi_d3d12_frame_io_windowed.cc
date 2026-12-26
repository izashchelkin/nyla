static void
D3D12ReadCompositionTiming()
{
    if (!rhi->DwmGetCompositionTimingInfo)
        return;

    DWM_TIMING_INFO Info{};
    Info.cbSize = sizeof(Info);
    if (FAILED(rhi->DwmGetCompositionTimingInfo(nullptr, &Info)))
        return;

    if (Info.rateRefresh.uiNumerator && Info.rateRefresh.uiDenominator) {
        RhiTiming.RefreshNs = (uint64_t)Info.rateRefresh.uiDenominator * 1'000'000'000ull / Info.rateRefresh.uiNumerator;
    } else if (Info.qpcRefreshPeriod) {
        RhiTiming.RefreshNs = TicksTo(Info.qpcRefreshPeriod, 1'000'000'000ull);
    }

    if (!Info.qpcVBlank)
        return;

    uint64_t At = TicksTo(Info.qpcVBlank, 1'000'000ull);
    if (At <= GetMonoTimeMicros()) {
        RhiTiming.VsyncAt = At;
        RhiTiming.VsyncDisplayed = true;
    }
}

static void
D3D12FrameAcquire(alloc* Scratch)
{
    RhiTiming.PresentWaitUs = 0;
    if (rhi->FrameLatencyWaitPending) {
        uint64_t End = 0;
        DWORD Wait = WaitForSingleObjectEx(rhi->FrameLatencyWaitable, 0, FALSE);
        if (Wait == WAIT_TIMEOUT) {
            uint64_t Start = GetMonoTimeMicros();
            Wait = WaitForSingleObjectEx(rhi->FrameLatencyWaitable, FRAME_LATENCY_WAIT_TIMEOUT_MS, FALSE);
            End = GetMonoTimeMicros();
            RhiTiming.PresentWaitUs = End - Start;
        }

        if (Wait == WAIT_OBJECT_0 && End && !rhi->DwmGetCompositionTimingInfo) {
            RhiTiming.VsyncAt = End;
            RhiTiming.VsyncDisplayed = false;
        }

        if (Wait == WAIT_OBJECT_0 && (End || rhi->DwmGetCompositionTimingInfo))
            RhiTiming.DisplayedFrame = rhi->FrameLatencyFrame;

        rhi->FrameLatencyWaitPending = false;
    }

    D3D12ReadCompositionTiming();

    if ((rhi->Flags & State_RecreateSwapchain) || !rhi->Swapchain) {
        CreateOrResizeSwapchain(Scratch);
        rhi->Flags &= ~State_RecreateSwapchain;
    }

    if (rhi->Flags & State_SwapchainUsable)
        rhi->SwapChainIndex = rhi->Swapchain->GetCurrentBackBufferIndex();
}

static void
D3D12FramePresent()
{
    if (!(rhi->Flags & State_SwapchainUsable))
        return;

    DXGI_PRESENT_PARAMETERS Parameters{};
    Parameters.DirtyRectsCount = rhi->PresentRectCount;
    Parameters.pDirtyRects = rhi->PresentRectCount ? rhi->PresentRects : nullptr;
    rhi->PresentRectCount = 0;

    HRESULT PresentResult = rhi->Swapchain->Present1(1, 0, &Parameters);
    if (PresentResult == DXGI_STATUS_OCCLUDED || FAILED(PresentResult)) {
        rhi->Flags |= State_RecreateSwapchain;
    } else {
        rhi->FrameLatencyWaitPending = true;
        if (rhi->PreserveOutput)
            rhi->SwapChainPresented[rhi->SwapChainIndex] = rhi->FrameMarkerIndex;
    }

    rhi->FrameLatencyFrame = RhiTiming.Submitted + 1;
}
