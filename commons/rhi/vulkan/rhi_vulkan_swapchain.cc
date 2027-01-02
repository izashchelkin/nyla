
#define PRESENT_WAIT_TIMEOUT_NS 100000000ull
#define VSYNC_FILTER_RESET_US 4000000
#define VSYNC_FILTER_CREEP 16

static void
VulkanStampVsync(uint64_t At)
{
    uint64_t RefreshNs = RhiGetTiming().RefreshNs;
    uint64_t Prev = RhiState->Timing.VsyncAt;
    if (RhiState->Timing.VsyncDisplayed || !Prev || At < Prev || At - Prev >= VSYNC_FILTER_RESET_US ||
        RefreshNs != RhiState->VsyncRefreshNs) {
        RhiState->Timing.VsyncAt = At;
        RhiState->VsyncRefreshNs = RefreshNs;
        RhiState->Timing.VsyncDisplayed = false;
        return;
    }

    uint64_t Offset = (At - Prev) * 1000 % RefreshNs;
    if (Offset > RefreshNs - RefreshNs / 4) {
        RhiState->Timing.VsyncAt = At;
        return;
    }

    uint64_t Base = At - Offset / 1000;
    if (Offset > RefreshNs / 4) {
        RhiState->Timing.VsyncAt = Base;
        return;
    }

    RhiState->Timing.VsyncAt = Base + Offset / 1000 / VSYNC_FILTER_CREEP;
}

static void
VulkanDestroyWaylandOutputs()
{
    for (uint32_t i = 0; i < RhiState->SwapChainCount; ++i) {
        rhi_texture Texture = RhiState->SwapChain[i].View->Texture;
        RhiDestroyRenderTargetView(RhiState->SwapChain[i].View);
        RhiDestroyTexture(Texture);
        WlDestroyBuffer(i);
        RhiState->SwapChain[i].View = nullptr;
        RhiState->SwapChain[i].Presented = 0;
    }

    RhiState->SwapChainCount = 0;
    RhiState->SwapChainIndex = 0;
}

static void
VulkanCreateWaylandOutputs()
{
    if (!WinState->Opened)
        WinOpen();

    ASSERT_ALWAYS(RhiState->Capabilities.Flags & Capability_ExportTexture, "wayland output needs dma-buf export");
    VulkanDestroyWaylandOutputs();

    uint32_t Width;
    uint32_t Height;
    WinGetSize(&Width, &Height);
    if (!Width || !Height)
        return;

    uint64_t* Modifiers;
    uint32_t ModifiersCount = WlGetPresentModifiers(&Modifiers);
    if (!ModifiersCount)
        return;

    for (uint32_t i = 0; i < WAYLAND_PRESENT_BUFFERS; ++i) {
        rhi_shared_texture Export{};
        rhi_texture Texture = RhiCreateExportedTexture(
            "wayland output", Width, Height, (rhi_texture_usage)(TextureUsage_ColorTarget | TextureUsage_TransferDst),
            B8G8R8A8_sRGB, Modifiers, ModifiersCount, &Export);
        ASSERT_ALWAYS(Texture, "no shared dma-buf modifier with the compositor");

        WlCreateBuffer(i, Export.Fd, Export.Offset, Export.Pitch, Export.Modifier, Width, Height);
        close(Export.Fd);

        RhiState->SwapChain[i].View = RhiCreateRenderTargetView("wayland output view", Texture, TextureFormatNone);
        RhiState->SwapChainCount = i + 1;
    }
}

static void
VulkanAcquireWaylandOutput()
{
    RhiState->Timing.PresentWaitUs = 0;

    uint32_t Width;
    uint32_t Height;
    WinGetSize(&Width, &Height);

    bool Resized = false;
    if (RhiState->SwapChainCount) {
        rhi_texture Texture = RhiState->SwapChain[0].View->Texture;
        Resized = Texture->Extent.width != Width || Texture->Extent.height != Height;
    }

    if ((RhiState->Flags & State_RecreateSwapchain) || !RhiState->SwapChainCount || Resized)
        VulkanCreateWaylandOutputs();

    RhiState->Flags &= ~(State_SwapchainUsable | State_RecreateSwapchain);
    if (!RhiState->SwapChainCount) {
        RhiState->Flags |= State_RecreateSwapchain;
        return;
    }

    uint64_t WaitStart = GetMonoTimeMicros();
    uint32_t Slot = WlAcquireBuffer(RhiState->SwapChainCount);
    RhiState->Timing.PresentWaitUs = GetMonoTimeMicros() - WaitStart;

    if (WinState->Presentation) {
        if (WinState->DisplayedFrame != RhiState->Timing.DisplayedFrame)
            RhiReportVsync(WinState->DisplayedAt, WinState->DisplayedRefreshNs, WinState->DisplayedFrame);
    } else if (WinState->FrameDoneAt != RhiState->WaylandFrameDoneAt) {
        RhiState->WaylandFrameDoneAt = WinState->FrameDoneAt;
        VulkanStampVsync(WinState->FrameDoneAt);
    }

    if (Slot == UINT32_MAX)
        return;

    RhiState->SwapChainIndex = Slot;
    RhiState->Flags |= State_SwapchainUsable;
}

static void
VulkanPresentWaylandOutput()
{
    RhiWaitCmdList(RhiState->GraphicsQueue.Cmd);

    rhi_texture Texture = RhiState->SwapChain[RhiState->SwapChainIndex].View->Texture;
    WlPresentBuffer(RhiState->SwapChainIndex, Texture->Extent.width, Texture->Extent.height,
                    RhiState->Timing.Submitted + 1);

    if (RhiState->PreserveOutput)
        RhiState->SwapChain[RhiState->SwapChainIndex].Presented = RhiState->FrameMarkerIndex;
}


static rhi_render_target_view
RhiGetBackbufferView()
{
    return RhiState->SwapChain[RhiState->SwapChainIndex].View;
}

static uint32_t
RhiGetOutputAge()
{
    DASSERT(RhiState->Flags & State_FrameRecording);

    if (!(RhiState->Flags & State_SwapchainUsable))
        return 0;

    uint64_t Presented = RhiState->SwapChain[RhiState->SwapChainIndex].Presented;
    if (!Presented)
        return 0;

    return (uint32_t)(RhiState->FrameMarkerIndex - Presented);
}

static void
RhiSetPresentRects(rhi_rect* Rects, uint32_t Count)
{
    DASSERT((RhiState->Flags & State_FrameRecording) && (Rects || !Count) && Count <= RHI_MAX_PRESENT_RECTS);
}

static void
RhiTriggerSwapchainRecreate()
{
    RhiState->Flags |= State_RecreateSwapchain;
}
