static rhi_render_target_view
RhiGetBackbufferView()
{
    DASSERT(rhi->Flags & State_SwapchainUsable);

    return &rhi->BackbufferView;
}

static void
RhiTriggerSwapchainRecreate()
{
}

static uint64_t
MetalPresentedAt(CFTimeInterval At)
{
    if (At <= 0)
        return 0;

    CFTimeInterval Age = CACurrentMediaTime() - At;
    uint64_t Now = GetMonoTimeMicros();
    uint64_t AgeUs = Age > 0 ? (uint64_t)(Age * 1e6) : 0;

    return AgeUs < Now ? Now - AgeUs : 0;
}

static void
MetalWaitPresented()
{
    if (rhi->PresentCount <= METAL_DISPLAY_LAG)
        return;

    uint64_t Count = rhi->PresentCount - METAL_DISPLAY_LAG;
    if (Count == rhi->PresentSeen)
        return;

    metal_present* Present = rhi->Presents + Count % METAL_PRESENTS;
    if (AtomicLoad64(&Present->Count) != Count) {
        uint64_t Start = GetMonoTimeMicros();
        dispatch_time_t Deadline = dispatch_time(DISPATCH_TIME_NOW, METAL_PRESENT_TIMEOUT_NS);
        while (AtomicLoad64(&Present->Count) != Count) {
            if (dispatch_semaphore_wait(rhi->PresentSignal, Deadline))
                break;
        }

        RhiTiming.PresentWaitUs = GetMonoTimeMicros() - Start;
    }

    rhi->PresentSeen = Count;
    uint64_t At = AtomicLoad64(&Present->At);
    if (AtomicLoad64(&Present->Count) != Count || !At)
        return;

    RhiTiming.VsyncAt = At;
    RhiTiming.VsyncDisplayed = true;
    RhiTiming.DisplayedFrame = rhi->PresentFrames[Count % METAL_PRESENTS];
}

static void
MetalReadDisplay()
{
    NSScreen* Screen = [MacWindow->Window screen];
    if (!Screen || Screen.minimumRefreshInterval <= 0)
        return;

    RhiTiming.RefreshNs = (uint64_t)(Screen.minimumRefreshInterval * 1e9);
    RhiTiming.VariableRefresh = Screen.maximumRefreshInterval > Screen.minimumRefreshInterval * 1.5;
}

static void
MetalBootstrapPool()
{
}

static void
MetalBootstrapOutput(rhi_init_desc* Config)
{
    WinOpen();
    rhi->Layer = [MacWindow->Layer retain];
    rhi->Layer.device = rhi->Dev;
    rhi->Layer.pixelFormat = MTLPixelFormatBGRA8Unorm_sRGB;

    CGColorSpaceRef Space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    rhi->Layer.colorspace = Space;
    CGColorSpaceRelease(Space);
    rhi->Layer.framebufferOnly = Config->DirectOutputOnly ? YES : NO;
    rhi->Layer.displaySyncEnabled = YES;
    rhi->Layer.maximumDrawableCount = 2;
    rhi->Layer.allowsNextDrawableTimeout = YES;
    rhi->PresentSignal = dispatch_semaphore_create(0);
    RhiTiming.DisplayLag = METAL_DISPLAY_LAG;
    MetalReadDisplay();
}

static void
MetalFrameRecycle()
{
}

static void
MetalFrameAcquire()
{
    [rhi->Drawable release];
    rhi->Drawable = nil;
    rhi->Flags &= ~State_SwapchainUsable;
    rhi->Backbuffer = rhi_texture_data{};
    rhi->BackbufferView = rhi_texture_view_data{};
    RhiTiming.PresentWaitUs = 0;
    MetalWaitPresented();
    MetalReadDisplay();

    uint32_t Width;
    uint32_t Height;
    WinGetSize(&Width, &Height);

    if (Width && Height) {
        uint64_t WaitStart = GetMonoTimeMicros();
        rhi->Drawable = [[rhi->Layer nextDrawable] retain];
        RhiTiming.PresentWaitUs += GetMonoTimeMicros() - WaitStart;
        if (rhi->Drawable) {
            rhi->Backbuffer.Texture = rhi->Drawable.texture;
            rhi->Backbuffer.Format = B8G8R8A8_sRGB;
            rhi->Backbuffer.Usage = TextureUsage_ColorTarget;

            if (!rhi->Layer.framebufferOnly)
                rhi->Backbuffer.Usage = (rhi_texture_usage)(rhi->Backbuffer.Usage | TextureUsage_TransferSrc |
                                                            TextureUsage_TransferDst);

            rhi->BackbufferView.Texture = &rhi->Backbuffer;
            rhi->BackbufferView.View = rhi->Drawable.texture;
            rhi->Flags |= State_SwapchainUsable;
        }
    }
}

static void
MetalFramePresent(rhi_cmdlist Cmd)
{
    if (rhi->Flags & State_SwapchainUsable) {
        uint64_t Count = ++rhi->PresentCount;
        metal_present* Present = rhi->Presents + Count % METAL_PRESENTS;
        rhi->PresentFrames[Count % METAL_PRESENTS] = RhiTiming.Submitted + 1;
        [rhi->Drawable addPresentedHandler:^(id<MTLDrawable> Drawable) {
          AtomicStore64(&Present->At, MetalPresentedAt(Drawable.presentedTime));
          AtomicStore64(&Present->Count, Count);
          dispatch_semaphore_signal(rhi->PresentSignal);
        }];
        [Cmd->CommandBuffer presentDrawable:rhi->Drawable];
    }
}
