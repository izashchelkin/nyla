
#define PRESENT_WAIT_TIMEOUT_NS 100000000ull
#define VSYNC_FILTER_RESET_US 4000000
#define VSYNC_FILTER_CREEP 16

static void
VulkanStampVsync(uint64_t At)
{
    uint64_t RefreshNs = RhiGetTiming().RefreshNs;
    uint64_t Prev = RhiTiming.VsyncAt;
    if (RhiTiming.VsyncDisplayed || !Prev || At < Prev || At - Prev >= VSYNC_FILTER_RESET_US ||
        RefreshNs != rhi->VsyncRefreshNs) {
        RhiTiming.VsyncAt = At;
        rhi->VsyncRefreshNs = RefreshNs;
        RhiTiming.VsyncDisplayed = false;
        return;
    }

    uint64_t Offset = (At - Prev) * 1000 % RefreshNs;
    if (Offset > RefreshNs - RefreshNs / 4) {
        RhiTiming.VsyncAt = At;
        return;
    }

    uint64_t Base = At - Offset / 1000;
    if (Offset > RefreshNs / 4) {
        RhiTiming.VsyncAt = Base;
        return;
    }

    RhiTiming.VsyncAt = Base + Offset / 1000 / VSYNC_FILTER_CREEP;
}

static void
VulkanDestroyWaylandOutputs()
{
    for (uint32_t i = 0; i < rhi->SwapChainCount; ++i) {
        rhi_texture Texture = rhi->SwapChain[i].View->Texture;
        RhiDestroyRenderTargetView(rhi->SwapChain[i].View);
        RhiDestroyTexture(Texture);
        WlDestroyBuffer(i);
        rhi->SwapChain[i].View = nullptr;
        rhi->SwapChain[i].Presented = 0;
    }

    rhi->SwapChainCount = 0;
    rhi->SwapChainIndex = 0;
}

static void
VulkanCreateWaylandOutputs()
{
    if (!WinOpened)
        WinOpen();

    ASSERT_ALWAYS(rhi->Capabilities.Flags & Capability_ExportTexture, "wayland output needs dma-buf export");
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

        rhi->SwapChain[i].View = RhiCreateRenderTargetView("wayland output view", Texture, TextureFormatNone);
        rhi->SwapChainCount = i + 1;
    }
}

static void
VulkanAcquireWaylandOutput()
{
    RhiTiming.PresentWaitUs = 0;

    uint32_t Width;
    uint32_t Height;
    WinGetSize(&Width, &Height);

    bool Resized = false;
    if (rhi->SwapChainCount) {
        rhi_texture Texture = rhi->SwapChain[0].View->Texture;
        Resized = Texture->Extent.width != Width || Texture->Extent.height != Height;
    }

    if ((rhi->Flags & State_RecreateSwapchain) || !rhi->SwapChainCount || Resized)
        VulkanCreateWaylandOutputs();

    rhi->Flags &= ~(State_SwapchainUsable | State_RecreateSwapchain);
    if (!rhi->SwapChainCount) {
        rhi->Flags |= State_RecreateSwapchain;
        return;
    }

    uint64_t WaitStart = GetMonoTimeMicros();
    uint32_t Slot = WlAcquireBuffer(rhi->SwapChainCount);
    RhiTiming.PresentWaitUs = GetMonoTimeMicros() - WaitStart;

    if (Wl->Presentation) {
        if (Wl->DisplayedFrame != RhiTiming.DisplayedFrame)
            RhiReportVsync(Wl->DisplayedAt, Wl->DisplayedRefreshNs, Wl->DisplayedFrame);
    } else if (Wl->FrameDoneAt != rhi->WaylandFrameDoneAt) {
        rhi->WaylandFrameDoneAt = Wl->FrameDoneAt;
        VulkanStampVsync(Wl->FrameDoneAt);
    }

    if (Slot == UINT32_MAX)
        return;

    rhi->SwapChainIndex = Slot;
    rhi->Flags |= State_SwapchainUsable;
}

static void
VulkanPresentWaylandOutput()
{
    RhiWaitCmdList(rhi->GraphicsQueue.Cmd);

    rhi_texture Texture = rhi->SwapChain[rhi->SwapChainIndex].View->Texture;
    WlPresentBuffer(rhi->SwapChainIndex, Texture->Extent.width, Texture->Extent.height,
                    RhiTiming.Submitted + 1);

    if (rhi->PreserveOutput)
        rhi->SwapChain[rhi->SwapChainIndex].Presented = rhi->FrameMarkerIndex;
}


static rhi_render_target_view
RhiGetBackbufferView()
{
    return rhi->SwapChain[rhi->SwapChainIndex].View;
}

static uint32_t
RhiGetOutputAge()
{
    DASSERT(rhi->Flags & State_FrameRecording);

    if (!(rhi->Flags & State_SwapchainUsable))
        return 0;

    uint64_t Presented = rhi->SwapChain[rhi->SwapChainIndex].Presented;
    if (!Presented)
        return 0;

    return (uint32_t)(rhi->FrameMarkerIndex - Presented);
}

static void
RhiSetPresentRects(rhi_rect* Rects, uint32_t Count)
{
    DASSERT((rhi->Flags & State_FrameRecording) && (Rects || !Count) && Count <= RHI_MAX_PRESENT_RECTS);
}

static void
RhiTriggerSwapchainRecreate()
{
    rhi->Flags |= State_RecreateSwapchain;
}
