static rhi_render_target_view
RhiGetBackbufferView()
{
    DASSERT(RhiState->Flags & State_SwapchainUsable);

    return &RhiState->BackbufferView;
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
    if (RhiState->PresentCount <= METAL_DISPLAY_LAG)
        return;

    uint64_t Count = RhiState->PresentCount - METAL_DISPLAY_LAG;
    if (Count == RhiState->PresentSeen)
        return;

    metal_present* Present = RhiState->Presents + Count % METAL_PRESENTS;
    if (AtomicLoad64(&Present->Count) != Count) {
        uint64_t Start = GetMonoTimeMicros();
        dispatch_time_t Deadline = dispatch_time(DISPATCH_TIME_NOW, METAL_PRESENT_TIMEOUT_NS);
        while (AtomicLoad64(&Present->Count) != Count) {
            if (dispatch_semaphore_wait(RhiState->PresentSignal, Deadline))
                break;
        }

        RhiState->Timing.PresentWaitUs = GetMonoTimeMicros() - Start;
    }

    RhiState->PresentSeen = Count;
    uint64_t At = AtomicLoad64(&Present->At);
    if (AtomicLoad64(&Present->Count) != Count || !At)
        return;

    RhiState->Timing.VsyncAt = At;
    RhiState->Timing.VsyncDisplayed = true;
    RhiState->Timing.DisplayedFrame = RhiState->PresentFrames[Count % METAL_PRESENTS];
}

static void
MetalReadDisplay()
{
    NSScreen* Screen = [WinState->Window screen];
    if (!Screen || Screen.minimumRefreshInterval <= 0)
        return;

    RhiState->Timing.RefreshNs = (uint64_t)(Screen.minimumRefreshInterval * 1e9);
    RhiState->Timing.VariableRefresh = Screen.maximumRefreshInterval > Screen.minimumRefreshInterval * 1.5;
}

static void
MetalBootstrapPool()
{
}

static void
MetalBootstrapOutput(rhi_init_desc* Config)
{
    WinOpen();
    RhiState->Layer = [WinState->Layer retain];
    RhiState->Layer.device = RhiState->Dev;
    RhiState->Layer.pixelFormat = MTLPixelFormatBGRA8Unorm_sRGB;

    CGColorSpaceRef Space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    RhiState->Layer.colorspace = Space;
    CGColorSpaceRelease(Space);
    RhiState->Layer.framebufferOnly = Config->DirectOutputOnly ? YES : NO;
    RhiState->Layer.displaySyncEnabled = YES;
    RhiState->Layer.maximumDrawableCount = 2;
    RhiState->Layer.allowsNextDrawableTimeout = YES;
    RhiState->PresentSignal = dispatch_semaphore_create(0);
    RhiState->Timing.DisplayLag = METAL_DISPLAY_LAG;
    MetalReadDisplay();
}

static void
MetalFrameRecycle()
{
}

static void
MetalFrameAcquire()
{
    [RhiState->Drawable release];
    RhiState->Drawable = nil;
    RhiState->Flags &= ~State_SwapchainUsable;
    RhiState->Backbuffer = rhi_texture_data{};
    RhiState->BackbufferView = rhi_texture_view_data{};
    RhiState->Timing.PresentWaitUs = 0;
    MetalWaitPresented();
    MetalReadDisplay();

    uint32_t Width;
    uint32_t Height;
    WinGetSize(&Width, &Height);

    if (Width && Height) {
        uint64_t WaitStart = GetMonoTimeMicros();
        RhiState->Drawable = [[RhiState->Layer nextDrawable] retain];
        RhiState->Timing.PresentWaitUs += GetMonoTimeMicros() - WaitStart;
        if (RhiState->Drawable) {
            RhiState->Backbuffer.Texture = RhiState->Drawable.texture;
            RhiState->Backbuffer.Format = B8G8R8A8_sRGB;
            RhiState->Backbuffer.Usage = TextureUsage_ColorTarget;

            if (!RhiState->Layer.framebufferOnly)
                RhiState->Backbuffer.Usage = (rhi_texture_usage)(RhiState->Backbuffer.Usage | TextureUsage_TransferSrc |
                                                                 TextureUsage_TransferDst);

            RhiState->BackbufferView.Texture = &RhiState->Backbuffer;
            RhiState->BackbufferView.View = RhiState->Drawable.texture;
            RhiState->Flags |= State_SwapchainUsable;
        }
    }
}

static void
MetalFramePresent(rhi_cmdlist Cmd)
{
    if (RhiState->Flags & State_SwapchainUsable) {
        uint64_t Count = ++RhiState->PresentCount;
        metal_present* Present = RhiState->Presents + Count % METAL_PRESENTS;
        RhiState->PresentFrames[Count % METAL_PRESENTS] = RhiState->Timing.Submitted + 1;
        [RhiState->Drawable addPresentedHandler:^(id<MTLDrawable> Drawable) {
          AtomicStore64(&Present->At, MetalPresentedAt(Drawable.presentedTime));
          AtomicStore64(&Present->Count, Count);
          dispatch_semaphore_signal(RhiState->PresentSignal);
        }];
        [Cmd->CommandBuffer presentDrawable:RhiState->Drawable];
    }
}
