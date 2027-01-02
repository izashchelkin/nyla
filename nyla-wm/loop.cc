static void
WmMetricsInit()
{
    metrics* Metrics = &App->Metrics.Handle;
    App->Metrics.Composited = MetricsDeclare(Metrics, "frames.composited", MetricsKind_Counter, MetricsUnit_Count);
    App->Metrics.Scanout = MetricsDeclare(Metrics, "frames.scanout", MetricsKind_Counter, MetricsUnit_Count);
    App->Metrics.PresentFailed = MetricsDeclare(Metrics, "present.failed", MetricsKind_Counter, MetricsUnit_Count);
    App->Metrics.Modesets = MetricsDeclare(Metrics, "modesets", MetricsKind_Counter, MetricsUnit_Count);
    App->Metrics.RenderLate = MetricsDeclare(Metrics, "render.late", MetricsKind_Event, MetricsUnit_Nanoseconds);
    App->Metrics.RenderEarly = MetricsDeclare(Metrics, "render.early", MetricsKind_Event, MetricsUnit_Nanoseconds);
    App->Metrics.RenderOvertaken = MetricsDeclare(Metrics, "render.overtaken", MetricsKind_Counter, MetricsUnit_Count);
    App->Metrics.RenderWork = MetricsDeclare(Metrics, "render.work", MetricsKind_Event, MetricsUnit_Nanoseconds);
    App->Metrics.LoopSlow = MetricsDeclare(Metrics, "loop.slow", MetricsKind_Event, MetricsUnit_Nanoseconds);
    App->Metrics.Launch = MetricsDeclare(Metrics, "launch", MetricsKind_Event, MetricsUnit_Nanoseconds);
    App->Metrics.FlipMissed = MetricsDeclare(Metrics, "flip.missed", MetricsKind_Event, MetricsUnit_PartsPerMillion);
    App->Metrics.FlipIntervalRef = MetricsDeclare(Metrics, "flip.interval.ref", MetricsKind_Gauge, MetricsUnit_Nanoseconds);

    App->Metrics.FlipCompose = MetricsDeclare(Metrics, "flip.raw.compose.frame", MetricsKind_Event, MetricsUnit_Count);
    App->Metrics.FlipDirect = MetricsDeclare(Metrics, "flip.raw.direct.frame", MetricsKind_Event, MetricsUnit_Count);
    App->Metrics.FlipModeset = MetricsDeclare(Metrics, "flip.raw.modeset.frame", MetricsKind_Event, MetricsUnit_Count);
    App->Metrics.FlipQueued = MetricsDeclare(Metrics, "flip.raw.queued", MetricsKind_Event, MetricsUnit_Nanoseconds);
    App->Metrics.FlipReceived = MetricsDeclare(Metrics, "flip.raw.received", MetricsKind_Event, MetricsUnit_Nanoseconds);
    App->Metrics.FlipFeedback = MetricsDeclare(Metrics, "flip.raw.feedback", MetricsKind_Event, MetricsUnit_Nanoseconds);
    App->Metrics.FlipFallback = MetricsDeclare(Metrics, "flip.raw.fallback", MetricsKind_Event, MetricsUnit_Nanoseconds);
}

static void
ReserveFds()
{
    rlimit Files{};
    if (getrlimit(RLIMIT_NOFILE, &Files) == 0) {
        Files.rlim_cur = Files.rlim_max;
        setrlimit(RLIMIT_NOFILE, &Files);
    }

    int Fd = fcntl(App->SignalFd, F_DUPFD_CLOEXEC, MAX_CONNECTIONS + MAX_BACKBUFFER_POOLS);
    if (Fd >= 0)
        close(Fd);
}

static void
WmInit()
{
    backbuffer* Backbuffers = PUSH_ALLOC_UNINITIALIZED(&PermanentAlloc, backbuffer, MAX_BACKBUFFER_POOLS * POOL_BACKBUFFERS);
    for (uint32_t i = 0; i < MAX_BACKBUFFER_POOLS; ++i)
        App->BackbufferPools[i].Backbuffers = &Backbuffers[i * POOL_BACKBUFFERS];

    App->ListenFd = -1;
    App->ListenLockFd = -1;
    App->DmabufTableFd = -1;
    App->SyncDrmFd = -1;
    App->GpuFence = -1;
    App->Connections = PUSH_ALLOC(&PermanentAlloc, connection, MAX_CONNECTIONS);
    IoUringInit();

    sigset_t Signals;
    sigemptyset(&Signals);
    sigaddset(&Signals, SIGCHLD);
    DisplayAddSignals(&Signals);
    ASSERT_ALWAYS(sigprocmask(SIG_BLOCK, &Signals, nullptr) == 0);
    App->SignalFd = signalfd(-1, &Signals, SFD_CLOEXEC | SFD_NONBLOCK);
    ASSERT_ALWAYS(App->SignalFd >= 0);
    ReserveFds();

    for (uint32_t i = 0; i < COUNT(Globals); ++i) {
        uint32_t Kind = Globals[i].Kind;
        if (Kind != Object_Screen && Kind != Object_Dmabuf && Kind != Object_SyncManager)
            App->GlobalsEnabled |= 1u << i;
    }

    InputInit();
}

static void
RefreshScreen()
{
    screen_info Screen{};
    if (!DisplayRefreshScreen(&Screen))
        return;

    RenderResize(&Screen);
    DmabufUpdateScanout();
}

static bool
ScreenReady()
{
    return App->Stage == FrameStage_None && DisplayReady();
}

static bool
FlipDone()
{
    return App->Stage == FrameStage_Flip && DisplayFlipDone();
}

static void
SendFrameShown()
{
    uint64_t Ns = DisplayShownNs();
    App->Lock.Shown = App->PendingLock;
    App->Pointer.Dirty = true;

    for (uint32_t i = 0; i < App->WindowsCount; ++i) {
        surface_window* Window = &App->Windows[i];
        if (!Window->PresentFrame)
            continue;

        SendPresented(Window, Window->PresentContent, Ns, Window->PresentFrame);
        Window->PresentFrame = 0;
    }

    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i) {
        capture_session* Session = &App->CaptureSessions[i];
        if (!Session->Pending)
            continue;

        if (DisplayFrameLost())
            Session->Status = CaptureStatus_Failed;

        CaptureFinish(Session, Ns);
    }

    App->Stage = FrameStage_None;
}

static void
OnSigbus(int Signal, siginfo_t* Info, void* Context)
{
    uint8_t* Address = (uint8_t*)Info->si_addr;

    for (uint32_t i = 0; i < MAX_BACKBUFFER_POOLS; ++i) {
        backbuffer_pool* Pool = &App->BackbufferPools[i];
        if (Pool->Data && Address >= Pool->Data && Address < Pool->Data + Pool->Mapped) {
            mmap(Pool->Data, Pool->Mapped, PROT_READ, MAP_PRIVATE | MAP_FIXED | MAP_ANONYMOUS, -1, 0);
            return;
        }

        if (Pool->Writable && Address >= Pool->Writable && Address < Pool->Writable + Pool->Mapped) {
            Pool->Faulted = 1;
            mmap(Pool->Writable, Pool->Mapped, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_FIXED | MAP_ANONYMOUS, -1, 0);
            return;
        }
    }

    DisplayRestoreTty();
    signal(SIGBUS, SIG_DFL);
}

static backbuffer_pool*
FindDeadPool()
{
    for (uint32_t i = 0; i < MAX_BACKBUFFER_POOLS && App->DeadPools; ++i) {
        backbuffer_pool* Pool = &App->BackbufferPools[i];
        if (Pool->Handle && !Pool->Refs)
            return Pool;
    }

    return nullptr;
}

static surface_window*
FindStaleTexture()
{
    for (uint32_t i = 0; i < App->WindowsCount; ++i) {
        surface_window* Window = &App->Windows[i];
        if (Window->Render.Texture && (!Window->Handle || WindowTexture(Window)))
            return Window;
    }

    return nullptr;
}

static void
FreePoolTexture(backbuffer_pool* Pool)
{
    if (Pool->Texture) {
        RhiDestroySampledTextureView(Pool->Sampled);
        RhiDestroyTexture(Pool->Texture);
        Pool->Texture = nullptr;
    }

    DisplayFreeFramebuffer(Pool);
}

static void
UnmapPool(backbuffer_pool* Pool)
{
    if (Pool->Mapped) {
        uint64_t End = ALIGN_UP(Pool->Mapped, (uint64_t)MEMPAGE_SIZE);
        uint64_t Size = MIN(End, (uint64_t)PAGE_TABLE_SPAN);
        Pool->Mapped = End - Size;
        munmap(Pool->Data + Pool->Mapped, Size);
        if (Pool->Writable)
            munmap(Pool->Writable + Pool->Mapped, Size);
    }

    if (Pool->Mapped)
        return;

    ResetBackbufferPool(Pool);
    --App->DeadPools;
}

static void
FinishCapture()
{
    FinishScreenShareFrames(true);
    FinishFrame();
}

static void
PresentFrame()
{
    CloseGpuFence();

    uint64_t Now = GetMonoTimeNanos();
    MetricsEvent(&App->Metrics.Handle, App->Metrics.RenderWork, (int64_t)(Now - App->WorkAt));

    if (App->CursorScheduled)
        CursorPlaneUpdate();

    if (DisplayPresent())
        App->OutputIndex = (App->OutputIndex + 1) % App->OutputsCount;
    else
        MetricsAdd(&App->Metrics.Handle, App->Metrics.PresentFailed, 1);

    QueueScreenShareFrames();
    if (App->CopiesCount)
        App->Stage = FrameStage_Capture;
    else
        FinishCapture();
}

static bool
RenderPaused(uint64_t Now, uint64_t StartAt)
{
    uint64_t WaitNs = (MAX(StartAt, Now) - Now) * 1000;

    return PresentClockNs() + WaitNs - App->RenderedNs > RENDER_PAUSE_NS;
}

static uint64_t
WmNextStartNs()
{
    if (!App->RenderDirty || !DisplayConnected())
        return UINT64_MAX;

    if (App->RenderScheduled)
        return App->RenderAt * 1000;

    uint64_t Now = GetMonoTimeMicros();
    uint64_t StartAt = FrameClockStartAt(Now);

    return RenderPaused(Now, StartAt) ? 0 : StartAt * 1000;
}

static void
SubmitFrame()
{
    RhiFrameEnd(&App->Scratch);
    FrameClockSubmitted();
    App->GpuFence = RhiExportCmdListFence(RhiState->GraphicsQueue.Cmd);
    App->Stage = FrameStage_Gpu;

    uint64_t Now = GetMonoTimeNanos();
    App->GpuDueNs = Now + App->FrameClock.GpuUs * 1000;

    if (App->GpuFence < 0)
        PresentFrame();
}

static uint32_t
BackgroundNext()
{
    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i) {
        if (App->Connections[i].Used && App->Connections[i].ImportWindow)
            return BackgroundWork_Import;
    }

    uint32_t Scan = MenuScanWork(&App->Menu);
    if (Scan)
        return Scan;

    if (FindStaleTexture())
        return BackgroundWork_FreeTexture;

    backbuffer_pool* Pool = FindDeadPool();
    if (!Pool)
        return BackgroundWork_None;

    return Pool->Texture || Pool->ScanoutFb ? BackgroundWork_FreeTexture : BackgroundWork_Unmap;
}

static void
BackgroundRun(uint32_t Work)
{
    switch (Work) {
    case BackgroundWork_Import: {
        connection* Connection = App->Connections;
        while (!Connection->Used || !Connection->ImportWindow)
            ++Connection;

        WaylandImport(Connection);
    } break;

    case BackgroundWork_Scan: {
        MenuScanStep(&App->Menu);
    } break;

    case BackgroundWork_Sort: {
        MenuFinishScan();
    } break;

    case BackgroundWork_FreeTexture: {
        surface_window* Window = FindStaleTexture();
        if (Window)
            RenderFreeTexture(&Window->Render);
        else
            FreePoolTexture(FindDeadPool());
    } break;

    case BackgroundWork_Unmap: {
        UnmapPool(FindDeadPool());
    } break;
    }
}

static uint64_t
BackgroundDueNs()
{
    uint64_t Due = App->Stage == FrameStage_Gpu ? App->GpuDueNs : WmNextStartNs();
    if (App->CursorScheduled) {
        uint64_t Clock = PresentClockNs();
        Due = MIN(Due, GetMonoTimeNanos() + (App->CursorAt > Clock ? App->CursorAt - Clock : 0));
    }

    return Due;
}

static bool
FrameCopying()
{
    return App->Stage == FrameStage_Upload || App->Stage == FrameStage_Capture;
}

static bool
BackgroundFits(uint32_t Work, uint64_t DueNs)
{
    if (FrameCopying())
        return false;

    if (FrameRunning() && (Work == BackgroundWork_FreeTexture || Work == BackgroundWork_Unmap))
        return false;

    if (!FrameRunning() && App->BackgroundFrame != App->Frame)
        return true;

    return GetMonoTimeNanos() + App->BackgroundNs[Work] <= DueNs;
}

static void
WmBackground()
{
    uint32_t Work = BackgroundNext();
    if (!Work) {
        App->BackgroundFrame = App->Frame;
        return;
    }

    uint64_t DueNs = BackgroundDueNs();
    while (Work && BackgroundFits(Work, DueNs)) {
        uint64_t Begin = GetMonoTimeNanos();
        BackgroundRun(Work);

        uint64_t* Cost = &App->BackgroundNs[Work];
        *Cost = (*Cost * 7 + GetMonoTimeNanos() - Begin) / 8;
        App->BackgroundFrame = App->Frame;

        if (Work == BackgroundWork_Import || Work == BackgroundWork_Sort || IoUringEventWaiting())
            return;

        Work = BackgroundNext();
    }
}

static void
WmRender(uint64_t LoopAt)
{
    metrics* Metrics = &App->Metrics.Handle;
    if (App->RenderDirty && App->Stage != FrameStage_None && App->RenderAt > LoopAt) {
        App->RenderAt = 0;
        MetricsAdd(Metrics, App->Metrics.RenderOvertaken, 1);
    }

    if (!App->RenderDirty || !ScreenReady())
        return;

    backbuffer_pool* Scanout = RenderScanoutPool();
    if (Scanout && App->CursorScheduled)
        CursorPlaneUpdate();

    if (Scanout && RenderScanout(Scanout)) {
        App->RenderScheduled = false;
        App->RenderAt = 0;
        App->Stage = FrameStage_Flip;
        MetricsAdd(Metrics, App->Metrics.Scanout, 1);
        return;
    }

    bool Unpaced = false;
    if (!App->RenderScheduled) {
        App->RenderScheduled = true;
        App->RenderAt = FrameClockStartAt(LoopAt);
        Unpaced = RenderPaused(LoopAt, App->RenderAt);
    }

    if (App->RenderAt > LoopAt && !Unpaced)
        return;

    App->RenderScheduled = false;
    FrameClockStart(App->RenderAt, LoopAt, Unpaced);
    if (Unpaced) {
        MetricsEvent(Metrics, App->Metrics.RenderEarly, (int64_t)(MAX(App->RenderAt, LoopAt) - LoopAt) * 1000);
    } else if (App->RenderAt) {
        MetricsEvent(Metrics, App->Metrics.RenderLate, (int64_t)(LoopAt - App->RenderAt) * 1000);
    }

    App->SubmitDueNs = App->FrameClock.DeadlineAt * 1000;

    App->WorkAt = GetMonoTimeNanos();
    RenderFrame();
    App->Stage = FrameStage_Upload;
    MetricsAdd(Metrics, App->Metrics.Composited, 1);
}

static void
WmFlushConnections()
{
    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i) {
        connection* Connection = &App->Connections[i];
        if (Connection->Used)
            WaylandFlush(Connection);
    }

    IoUringFlush();
}

static void
WmSettle()
{
    ApplyLayout();
    InputSync();
    CursorPlaneCheck();
}

static void
WmUpdate()
{
    uint64_t LoopAt = GetMonoTimeMicros();

    if (FlipDone())
        SendFrameShown();

    if (DisplayRefreshWanted() && ScreenReady())
        RefreshScreen();

    WmSettle();
    WmFlushConnections();
    WmRender(LoopAt);

    if (App->Stage == FrameStage_Upload && RenderCopyPaced(App->SubmitDueNs))
        SubmitFrame();

    if (App->Stage == FrameStage_Capture && RenderCopyPaced(WmNextStartNs()))
        FinishCapture();

    WmUpdateCursor();
    WmSettle();
    WmBackground();
}

static int32_t
PollTimeout(int32_t Timeout, uint64_t Now, uint64_t At)
{
    if (!At)
        return Timeout;

    uint64_t Delay = At > Now ? At - Now : 0;
    int32_t Next = (int32_t)MIN(Delay, (uint64_t)INT_MAX);
    return Timeout < 0 ? Next : MIN(Timeout, Next);
}

static uint64_t
WmWaitNs(int32_t TimeoutMs)
{
    uint64_t Now = GetMonoTimeMillis();
    TimeoutMs = PollTimeout(TimeoutMs, Now, App->Keyboard.RepeatAt);
    TimeoutMs = PollTimeout(TimeoutMs, Now, DisplayWakeAt());
    TimeoutMs = PollTimeout(TimeoutMs, Now, App->ClockAt);

    if (App->IoUring.Reaped || App->LayoutDirty || FrameCopying() || FlipDone())
        return 0;

    uint32_t Work = BackgroundNext();
    if (Work && BackgroundFits(Work, BackgroundDueNs()))
        return 0;

    uint64_t WaitNs = TimeoutMs < 0 ? UINT64_MAX : (uint64_t)TimeoutMs * 1000000;
    if (App->RenderDirty && ScreenReady()) {
        uint64_t NowUs = GetMonoTimeMicros();
        WaitNs = MIN(WaitNs, App->RenderScheduled && App->RenderAt > NowUs ? (App->RenderAt - NowUs) * 1000 : 0);
    }

    if (App->CursorScheduled && !CursorHeld()) {
        uint64_t NowNs = PresentClockNs();
        WaitNs = MIN(WaitNs, App->CursorAt > NowNs ? App->CursorAt - NowNs : 0);
    }

    return WaitNs;
}

static uint64_t
ClockNextAt(uint64_t Now, uint64_t WallNs)
{
    return Now + 1001 - WallNs / 1000000 % 1000;
}

static void
ClockTick(uint64_t Now)
{
    uint64_t WallNs = MetricsWallNanos();
    App->ClockAt = ClockNextAt(Now, WallNs);
    SystemLoadUpdate(&App->SystemLoad, WallNs);
    RefreshScreen();

    if (!BarHidden() || DisplayFrameLost())
        App->RenderDirty = true;
}

static void
WmDispatch(int32_t TimeoutMs)
{
    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i) {
        connection* Connection = &App->Connections[i];
        if (!Connection->Used)
            continue;

        WaylandFlush(Connection);
        if (Connection->Failed) {
            WaylandDropConnection(Connection);
            TimeoutMs = 0;
            continue;
        }

        WaylandArm(Connection);
    }

    if (App->GpuFence >= 0 && !App->GpuFenceWatched) {
        App->GpuFenceWatched = true;
        IoUringPoll(IoUringEvent_Gpu, 0, App->GpuFenceTag, App->GpuFence, POLLIN);
    }

    DisplayWatch();
    IoUringWatch(IoUringEvent_Signals, App->SignalFd);
    IoUringWatch(IoUringEvent_Accept, App->ListenFd);

    IoUringEnter(WmWaitNs(TimeoutMs));
    uint64_t WorkAt = GetMonoTimeNanos();
    IoUringReap();
    App->IoUring.Reaped = false;

    if (IoUringTake(IoUringEvent_Gpu) && App->GpuFence >= 0)
        PresentFrame();

    DisplayDispatch();

    if (IoUringTake(IoUringEvent_Signals))
        ReadSignals();

    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i)
        WaylandComplete(&App->Connections[i]);

    if (IoUringTake(IoUringEvent_Accept))
        WaylandAccept(accept4(App->ListenFd, nullptr, nullptr, SOCK_CLOEXEC));

    if (IoUringTake(IoUringEvent_MenuProbe))
        MenuCollectProbes(&App->Menu);

    uint64_t Now = GetMonoTimeMillis();
    if (Now >= App->ClockAt)
        ClockTick(Now);

    DisplayAcquire(Now);
    KeyboardRepeat(Now);
    WmUpdate();

    uint64_t WorkNs = GetMonoTimeNanos() - WorkAt;
    if (WorkNs >= FrameClockRefreshNs() / 16)
        MetricsEvent(&App->Metrics.Handle, App->Metrics.LoopSlow, (int64_t)WorkNs);
}

static void
WmStart()
{
    DisplayPrepare();
    alloc Scratch = AllocAlloc(64 << 20);
    RenderBootstrap(&Scratch);

    screen_info Screen{};
    DisplayInit(&Scratch, &Screen);

    App->Scratch = Scratch;
    SetScreen(&Screen);

    LayoutInit(&App->Layout);
    LayoutSetMonitor(&App->Layout, rect{0, 0, App->LogicalWidth, App->LogicalHeight}, BAR_HEIGHT);

    struct sigaction Action{};
    Action.sa_sigaction = OnSigbus;
    Action.sa_flags     = SA_SIGINFO;
    sigemptyset(&Action.sa_mask);
    sigaction(SIGBUS, &Action, nullptr);

    App->LayoutDirty = true;
    App->RenderDirty = true;

    window_config Config{"nyla-wm", Screen.Width, Screen.Height, false, false};
    WinConfigure(&Config);
    RenderInit();
    DmabufInit();
    SystemLoadInit(&App->SystemLoad);
    uint64_t WallNs = MetricsWallNanos();
    App->ClockAt = ClockNextAt(GetMonoTimeMillis(), WallNs);
    SystemLoadUpdate(&App->SystemLoad, WallNs);

    WmUpdate();
}
