static void
WmMetricsInit()
{
    metrics* Metrics = &WmMetrics.Metrics;
    if (Wm->Headless)
        MetricsDisable(Metrics);
    else
        MetricsOpen(Metrics, "nyla-wm");

    WmMetrics.Composited = MetricsDeclare(Metrics, "frames.composited", MetricsKind_Counter, MetricsUnit_Count);
    WmMetrics.Scanout = MetricsDeclare(Metrics, "frames.scanout", MetricsKind_Counter, MetricsUnit_Count);
    WmMetrics.PresentFailed = MetricsDeclare(Metrics, "present.failed", MetricsKind_Counter, MetricsUnit_Count);
    WmMetrics.Modesets = MetricsDeclare(Metrics, "modesets", MetricsKind_Counter, MetricsUnit_Count);
    WmMetrics.CursorMoves = MetricsDeclare(Metrics, "cursor.moves", MetricsKind_Counter, MetricsUnit_Count);
    WmMetrics.RenderLate = MetricsDeclare(Metrics, "render.late", MetricsKind_Event, MetricsUnit_Nanoseconds);
    WmMetrics.RenderWork = MetricsDeclare(Metrics, "render.work", MetricsKind_Event, MetricsUnit_Nanoseconds);
    WmMetrics.RenderCpu = MetricsDeclare(Metrics, "render.cpu", MetricsKind_Event, MetricsUnit_Nanoseconds);
    WmMetrics.LoopSlow = MetricsDeclare(Metrics, "loop.slow", MetricsKind_Event, MetricsUnit_Nanoseconds);
    WmMetrics.Launch = MetricsDeclare(Metrics, "launch", MetricsKind_Event, MetricsUnit_Nanoseconds);
    WmMetrics.FlipLatency = MetricsDeclare(Metrics, "flip.latency", MetricsKind_Event, MetricsUnit_Nanoseconds);
    WmMetrics.FlipInterval = MetricsDeclare(Metrics, "flip.interval", MetricsKind_Event, MetricsUnit_Nanoseconds);
    WmMetrics.FlipIntervalRef = MetricsDeclare(Metrics, "flip.interval.ref", MetricsKind_Gauge, MetricsUnit_Nanoseconds);
}

static void
ReserveFds()
{
    rlimit Files{};
    if (getrlimit(RLIMIT_NOFILE, &Files) == 0) {
        Files.rlim_cur = Files.rlim_max;
        setrlimit(RLIMIT_NOFILE, &Files);
    }

    int Fd = fcntl(Wm->SignalFd, F_DUPFD_CLOEXEC, MAX_CONNECTIONS + MAX_BACKBUFFER_POOLS);
    if (Fd >= 0)
        close(Fd);
}

static void
WmInit(bool Headless)
{
    Wm = PUSH_ALLOC(&PermanentAlloc, wm, 1);
    Keyboard = &Wm->Keyboard;
    Pointer = &Wm->Pointer;
    backbuffer* Backbuffers = PUSH_ALLOC_UNINITIALIZED(&PermanentAlloc, backbuffer, MAX_BACKBUFFER_POOLS * POOL_BACKBUFFERS);
    for (uint32_t i = 0; i < MAX_BACKBUFFER_POOLS; ++i)
        Wm->BackbufferPools[i].Backbuffers = &Backbuffers[i * POOL_BACKBUFFERS];

    Wm->ListenFd = -1;
    Wm->ListenLockFd = -1;
    Wm->InputInotify = -1;
    Wm->DmabufTableFd = -1;
    Wm->SyncDrmFd = -1;
    Wm->GpuFence = -1;
    Wm->Connections = PUSH_ALLOC(&PermanentAlloc, connection, MAX_CONNECTIONS);
    Wm->Headless = Headless;
    IoUringInit();

    sigset_t Signals;
    sigemptyset(&Signals);
    sigaddset(&Signals, SIGCHLD);
    if (!Wm->Headless) {
        sigaddset(&Signals, SIGTERM);
        sigaddset(&Signals, SIGINT);
        sigaddset(&Signals, SIGHUP);
        sigaddset(&Signals, SIGQUIT);
    }

    ASSERT_ALWAYS(sigprocmask(SIG_BLOCK, &Signals, nullptr) == 0);
    Wm->SignalFd = signalfd(-1, &Signals, SFD_CLOEXEC | SFD_NONBLOCK);
    ASSERT_ALWAYS(Wm->SignalFd >= 0);
    ReserveFds();

    for (uint32_t i = 0; i < COUNT(Globals); ++i) {
        uint32_t Kind = Globals[i].Kind;
        if (Kind != Object_Screen && Kind != Object_Dmabuf && Kind != Object_SyncManager)
            Wm->GlobalsEnabled |= 1u << i;
    }

    InputInit();
}

static void
RefreshScreen()
{
    screen_info Screen{};
    if (!KmsRefreshScreen(&Screen))
        return;

    RenderResize(&Screen);
    Kms->Modeset = true;
    DmabufUpdateScanout();
    LOG("nyla-wm kms: %s %ux%u scale %u%%", Kms->Mirror ? "mirror" : "single display", Screen.Width, Screen.Height, ScreenScale(&Screen) * 100 / 120);
}

static bool
ScreenReady()
{
    return Wm->Stage == FrameStage_None && (!Kms || KmsReady());
}

static bool
FlipDone()
{
    return Wm->Stage == FrameStage_Flip && (!Kms || !Kms->FlipPending);
}

static void
SendFrameShown()
{
    uint64_t Ns = Kms && Kms->LastFlipNs > Wm->RenderedNs ? Kms->LastFlipNs : PresentClockNs();
    Wm->Lock.Shown = Wm->PendingLock;
    Pointer->Dirty = true;

    for (uint32_t i = 0; i < Wm->WindowsCount; ++i) {
        surface_window* Window = &Wm->Windows[i];
        if (!Window->PresentFrame)
            continue;

        SendFrameDone(Window, (uint32_t)(Ns / 1000000));
        SendPresented(Window, Window->PresentContent, Ns, Window->PresentFrame);
        Window->PresentFrame = 0;
    }

    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i) {
        capture_session* Session = &Wm->CaptureSessions[i];
        if (!Session->Pending)
            continue;

        if (Kms && (Kms->Modeset || !Kms->Connected))
            Session->Status = CaptureStatus_Failed;

        CaptureFinish(Session, Ns);
    }

    Wm->Stage = FrameStage_None;
}

static void
OnSigbus(int Signal, siginfo_t* Info, void* Context)
{
    uint8_t* Address = (uint8_t*)Info->si_addr;

    for (uint32_t i = 0; i < MAX_BACKBUFFER_POOLS; ++i) {
        backbuffer_pool* Pool = &Wm->BackbufferPools[i];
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

    if (Kms)
        KmsRestoreTty();

    signal(SIGBUS, SIG_DFL);
}

static backbuffer_pool*
FindDeadPool()
{
    for (uint32_t i = 0; i < MAX_BACKBUFFER_POOLS && Wm->DeadPools; ++i) {
        backbuffer_pool* Pool = &Wm->BackbufferPools[i];
        if (Pool->Handle && !Pool->Refs)
            return Pool;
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

    if (Pool->ScanoutFb) {
        KmsCloseClientFramebuffer(Pool->ScanoutFb, Pool->Handle);
        Pool->ScanoutFb = 0;
    }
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
    --Wm->DeadPools;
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

    metrics* Metrics = &WmMetrics.Metrics;
    MetricsEvent(Metrics, WmMetrics.RenderWork, (int64_t)(GetMonoTimeNanos() - Wm->WorkAt));

    if (Wm->CursorScheduled)
        CursorPlaneUpdate();

    if (!Kms || (Kms->Active && Kms->Connected && KmsPresent(Kms->Framebuffers[Wm->OutputIndex], 0)))
        Wm->OutputIndex = (Wm->OutputIndex + 1) % Wm->OutputsCount;
    else
        MetricsAdd(Metrics, WmMetrics.PresentFailed, 1);

    QueueScreenShareFrames();
    if (Wm->CopiesCount)
        Wm->Stage = FrameStage_Capture;
    else
        FinishCapture();
}

static uint64_t
WmNextStartNs()
{
    if (!Wm->RenderDirty || (Kms && !(Kms->Active && Kms->Connected)))
        return UINT64_MAX;

    return (Wm->RenderScheduled ? Wm->RenderAt : RhiLatencyStartAt(GetMonoTimeMicros())) * 1000;
}

static void
SubmitFrame()
{
    RhiFrameEnd(&Wm->Scratch);
    Wm->GpuFence = RhiExportCmdListFence(rhi->GraphicsQueue.Cmd);
    Wm->Stage = FrameStage_Gpu;

    uint64_t Now = GetMonoTimeNanos();
    Wm->GpuDueNs = Now + RhiGetLatencyInfo().GpuUs * 1000;
    MetricsEvent(&WmMetrics.Metrics, WmMetrics.RenderCpu, (int64_t)(Now - Wm->WorkAt));

    if (Wm->GpuFence < 0)
        PresentFrame();
}

static uint32_t
BackgroundNext()
{
    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i) {
        if (Wm->Connections[i].Used && Wm->Connections[i].ImportWindow)
            return BackgroundWork_Import;
    }

    uint32_t Scan = MenuScanWork(&Wm->Menu);
    if (Scan)
        return Scan;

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
        connection* Connection = Wm->Connections;
        while (!Connection->Used || !Connection->ImportWindow)
            ++Connection;

        WaylandImport(Connection);
    } break;

    case BackgroundWork_Scan: {
        MenuScanStep(&Wm->Menu);
    } break;

    case BackgroundWork_Sort: {
        MenuFinishScan();
    } break;

    case BackgroundWork_FreeTexture: {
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
    uint64_t Due = Wm->Stage == FrameStage_Gpu ? Wm->GpuDueNs : WmNextStartNs();
    if (Wm->CursorScheduled) {
        uint64_t Clock = PresentClockNs();
        Due = MIN(Due, GetMonoTimeNanos() + (Wm->CursorAt > Clock ? Wm->CursorAt - Clock : 0));
    }

    return Due;
}

static bool
BackgroundFits(uint32_t Work, uint64_t DueNs)
{
    if (Wm->Stage == FrameStage_Upload || Wm->Stage == FrameStage_Capture)
        return false;

    if (FrameRunning() && (Work == BackgroundWork_FreeTexture || Work == BackgroundWork_Unmap))
        return false;

    if (!FrameRunning() && Wm->BackgroundFrame != Wm->Frame)
        return true;

    return GetMonoTimeNanos() + Wm->BackgroundNs[Work] <= DueNs;
}

static void
WmBackground()
{
    uint32_t Work = BackgroundNext();
    if (!Work) {
        Wm->BackgroundFrame = Wm->Frame;
        return;
    }

    uint64_t DueNs = BackgroundDueNs();
    while (Work && BackgroundFits(Work, DueNs)) {
        uint64_t Begin = GetMonoTimeNanos();
        BackgroundRun(Work);

        uint64_t* Cost = &Wm->BackgroundNs[Work];
        *Cost = (*Cost * 7 + GetMonoTimeNanos() - Begin) / 8;
        Wm->BackgroundFrame = Wm->Frame;

        if (Work == BackgroundWork_Import || Work == BackgroundWork_Sort || IoUringEventWaiting())
            return;

        Work = BackgroundNext();
    }
}

static void
WmRender(uint64_t LoopAt)
{
    if (!Wm->RenderDirty || !ScreenReady())
        return;

    metrics* Metrics = &WmMetrics.Metrics;
    backbuffer_pool* Scanout = RenderScanoutPool();
    if (Scanout && Wm->CursorScheduled)
        CursorPlaneUpdate();

    if (Scanout && RenderScanout(Scanout)) {
        Wm->RenderScheduled = false;
        Wm->Stage = FrameStage_Flip;
        MetricsAdd(Metrics, WmMetrics.Scanout, 1);
        return;
    }

    if (!Wm->RenderScheduled) {
        Wm->RenderScheduled = true;
        Wm->RenderAt = RhiLatencyStartAt(LoopAt);
    }

    if (Wm->RenderAt > LoopAt)
        return;

    Wm->RenderScheduled = false;
    RhiLatencyFrameStart(Wm->RenderAt, LoopAt);
    Wm->SubmitDueNs = RhiGetLatencyInfo().DeadlineAt * 1000;

    if (Wm->RenderAt)
        MetricsEvent(Metrics, WmMetrics.RenderLate, (int64_t)(LoopAt - Wm->RenderAt) * 1000);

    Wm->WorkAt = GetMonoTimeNanos();
    RenderFrame();
    Wm->Stage = FrameStage_Upload;
    MetricsAdd(Metrics, WmMetrics.Composited, 1);
}

static void
WmFlushConnections()
{
    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i) {
        connection* Connection = &Wm->Connections[i];
        if (Connection->Used)
            WaylandFlush(Connection);
    }

    IoUringFlush();
}

static void
WmUpdateCursor()
{
    if (!Wm->CursorScheduled || CursorHeld() || Wm->CursorAt > PresentClockNs())
        return;

    uint64_t DueNs = Wm->CursorAt;
    if (Wm->Libinput)
        InputDispatch();

    CursorPlaneUpdate();
    uint64_t Cost = MIN(PresentClockNs() - DueNs, KmsRefreshNs() / 4);
    Wm->CursorCostNs = MAX(Cost, Wm->CursorCostNs - Wm->CursorCostNs / 32);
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

    if (Kms && Kms->ToggleMirror && ScreenReady())
        RefreshScreen();

    WmSettle();
    WmFlushConnections();
    WmRender(LoopAt);

    if (Wm->Stage == FrameStage_Upload && RenderCopyPaced(Wm->SubmitDueNs))
        SubmitFrame();

    if (Wm->Stage == FrameStage_Capture && RenderCopyPaced(WmNextStartNs()))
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
    TimeoutMs = PollTimeout(TimeoutMs, Now, Keyboard->RepeatAt);
    if (Kms)
        TimeoutMs = PollTimeout(TimeoutMs, Now, Kms->AcquireAt);

    TimeoutMs = PollTimeout(TimeoutMs, Now, Wm->ClockAt);

    if (Wm->IoUring.Reaped || Wm->LayoutDirty || Wm->Stage == FrameStage_Upload || Wm->Stage == FrameStage_Capture || FlipDone())
        return 0;

    uint32_t Work = BackgroundNext();
    if (Work && BackgroundFits(Work, BackgroundDueNs()))
        return 0;

    uint64_t WaitNs = TimeoutMs < 0 ? UINT64_MAX : (uint64_t)TimeoutMs * 1000000;
    if (Wm->RenderDirty && ScreenReady()) {
        uint64_t NowUs = GetMonoTimeMicros();
        WaitNs = MIN(WaitNs, Wm->RenderScheduled && Wm->RenderAt > NowUs ? (Wm->RenderAt - NowUs) * 1000 : 0);
    }

    if (Wm->CursorScheduled && !CursorHeld()) {
        uint64_t NowNs = PresentClockNs();
        WaitNs = MIN(WaitNs, Wm->CursorAt > NowNs ? Wm->CursorAt - NowNs : 0);
    }

    return WaitNs;
}

static void
WmDispatch(int32_t TimeoutMs)
{
    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i) {
        connection* Connection = &Wm->Connections[i];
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

    if (Wm->GpuFence >= 0 && !Wm->GpuFenceWatched) {
        Wm->GpuFenceWatched = true;
        IoUringPoll(IoUringEvent_Gpu, 0, Wm->GpuFenceTag, Wm->GpuFence, POLLIN);
    }

    if (Kms) {
        IoUringWatch(IoUringEvent_Kms, Kms->Fd);
        IoUringWatch(IoUringEvent_KmsSignals, Kms->Signals);
    }

    if (Wm->Libinput)
        IoUringWatch(IoUringEvent_Input, libinput_get_fd(Wm->Libinput));

    IoUringWatch(IoUringEvent_Signals, Wm->SignalFd);
    IoUringWatch(IoUringEvent_InputDirectory, Wm->InputInotify);

    if (Wm->ListenFd >= 0 && !(Wm->IoUring.Watched & (1u << IoUringEvent_Accept))) {
        Wm->IoUring.Watched |= 1u << IoUringEvent_Accept;
        io_uring_sqe* Entry = IoUringPush(IoUringEvent_Accept, 0, 0);
        Entry->opcode       = IORING_OP_ACCEPT;
        Entry->fd           = Wm->ListenFd;
        Entry->accept_flags = SOCK_CLOEXEC;
    }

    IoUringEnter(WmWaitNs(TimeoutMs));
    uint64_t WorkAt = GetMonoTimeNanos();
    IoUringReap();
    Wm->IoUring.Reaped = false;

    if (IoUringTake(IoUringEvent_Gpu) && Wm->GpuFence >= 0)
        PresentFrame();

    if (IoUringTake(IoUringEvent_Kms))
        KmsDispatch();

    if (IoUringTake(IoUringEvent_KmsSignals))
        KmsHandleSignals();

    if (IoUringTake(IoUringEvent_Signals))
        ReadSignals();

    if (IoUringTake(IoUringEvent_Input))
        InputDispatch();

    if (IoUringTake(IoUringEvent_InputDirectory))
        InputDirectoryChanged();

    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i)
        WaylandComplete(&Wm->Connections[i]);

    if (IoUringTake(IoUringEvent_Accept))
        WaylandAccept(Wm->Accepted);

    if (IoUringTake(IoUringEvent_MenuProbe))
        MenuCollectProbes(&Wm->Menu);

    if (IoUringTake(IoUringEvent_SystemLoad)) {
        SystemLoadSample(&Wm->SystemLoad);
        Wm->RenderDirty = true;
    }

    uint64_t Now = GetMonoTimeMillis();
    if (Now >= Wm->ClockAt) {
        Wm->ClockAt = Now + 1000;
        SystemLoadRequest(&Wm->SystemLoad);
        RefreshScreen();
        Wm->RenderDirty = Wm->RenderDirty || !Wm->SystemLoad.Reading;
    }

    KmsAcquire(Now);
    KeyboardRepeat(Now);
    WmUpdate();

    uint64_t WorkNs = GetMonoTimeNanos() - WorkAt;
    if (WorkNs >= RhiGetTiming().RefreshNs / 16)
        MetricsEvent(&WmMetrics.Metrics, WmMetrics.LoopSlow, (int64_t)WorkNs);
}

static void
WmStart()
{
    if (!Wm->Headless)
        KmsPrepare();

    alloc Scratch = AllocAlloc(64 << 20);
    RenderBootstrap(&Scratch);

    screen_info Screen{.Width = 1920, .Height = 1080, .Refresh = 60000};
    if (Kms)
        KmsInit(&Scratch, &Screen);

    Wm->Scratch = Scratch;
    SetScreen(&Screen);

    LayoutInit(&Wm->Layout);
    LayoutSetMonitor(&Wm->Layout, rect{0, 0, Wm->LogicalWidth, Wm->LogicalHeight}, BAR_HEIGHT);

    struct sigaction Action{};
    Action.sa_sigaction = OnSigbus;
    Action.sa_flags     = SA_SIGINFO;
    sigemptyset(&Action.sa_mask);
    sigaction(SIGBUS, &Action, nullptr);

    Wm->LayoutDirty = true;
    Wm->RenderDirty = true;

    window_config Config{"nyla-wm", Screen.Width, Screen.Height, false, false};
    WinConfigure(&Config);
    RenderInit();
    DmabufInit();
    SystemLoadInit(&Wm->SystemLoad);
    SystemLoadRequest(&Wm->SystemLoad);
    Wm->ClockAt = GetMonoTimeMillis() + 1000;

    if (Kms)
        RhiSetLowLatency(true);

    WmUpdate();
}
