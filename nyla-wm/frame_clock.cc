#define FRAME_MARGIN_MIN_US 250
#define FRAME_MARGIN_RECOVER 64
#define FRAME_ESTIMATE_DECAY 32

static uint64_t
FrameClockRefreshNs()
{
    uint64_t RefreshNs = App->FrameClock.RefreshNs;

    return RefreshNs ? RefreshNs : WinGetFrameIntervalUs() * 1000;
}

static void
FrameClockTrack(uint64_t* Estimate, uint64_t Value)
{
    if (Value > *Estimate) {
        *Estimate = Value;
    } else {
        *Estimate -= (*Estimate - Value) / FRAME_ESTIMATE_DECAY;
    }
}

static uint64_t
FrameClockReserveUs()
{
    frame_clock* Clock = &App->FrameClock;
    uint64_t RefreshUs = FrameClockRefreshNs() / 1000;

    return Clock->GpuUs + MAX((uint64_t)FRAME_MARGIN_MIN_US, RefreshUs / 20) + Clock->ExtraUs;
}

static uint64_t
FrameClockVblank(uint64_t Earliest)
{
    frame_clock* Clock = &App->FrameClock;
    uint64_t RefreshNs = FrameClockRefreshNs();
    uint64_t TakenAt = Clock->SubmitTargetAt;
    if (Clock->LandedFrame)
        TakenAt = MAX(TakenAt, Clock->LandedAt + (Clock->Submitted - Clock->LandedFrame) * (RefreshNs / 1000));

    return RhiLatencyVsync(Clock->VblankAt, RefreshNs, TakenAt, Earliest);
}

static bool
FrameClockSynced()
{
    frame_clock* Clock = &App->FrameClock;

    return Clock->VblankAt && GetMonoTimeMicros() + Clock->BlankingUs - Clock->VblankAt < KMS_VBLANK_VALID_NS / 1000;
}

static uint64_t
FrameClockStartAt(uint64_t ReadyAt)
{
    frame_clock* Clock = &App->FrameClock;
    if (!FrameClockSynced())
        return 0;

    uint64_t Lead = Clock->WakeUs + Clock->CpuUs + FrameClockReserveUs() + Clock->BlankingUs;

    return FrameClockVblank(ReadyAt + Lead) - Lead;
}

static void
FrameClockStart(uint64_t PlannedAt, uint64_t StartAt, bool Unpaced)
{
    frame_clock* Clock = &App->FrameClock;
    uint64_t Reserve = FrameClockReserveUs();
    Clock->PlannedAt = Unpaced ? 0 : PlannedAt;
    Clock->StartAt = StartAt;
    Clock->Unpaced = Unpaced;

    if (FrameClockSynced()) {
        Clock->TargetAt = FrameClockVblank(StartAt + Clock->CpuUs + Reserve + Clock->BlankingUs);
        Clock->DeadlineAt = Clock->TargetAt - Clock->BlankingUs - Reserve;
    } else {
        Clock->TargetAt = 0;
        Clock->DeadlineAt = StartAt + FrameClockRefreshNs() / 1000 - Reserve;
    }
}

static void
FrameClockSubmitted()
{
    frame_clock* Clock = &App->FrameClock;
    rhi_timing Timing = RhiGetTiming();
    uint64_t RefreshUs = FrameClockRefreshNs() / 1000;
    ++Clock->Submitted;
    Clock->SubmitAt = Timing.SubmitAt;
    Clock->SubmitTargetAt = Clock->TargetAt;

    uint64_t Cpu = Clock->SubmitAt > Clock->StartAt ? Clock->SubmitAt - Clock->StartAt : 0;
    FrameClockTrack(&Clock->CpuUs, MIN(Cpu, RefreshUs));
    FrameClockTrack(&Clock->GpuUs, MIN(Timing.GpuFrameNs / 1000, RefreshUs));

    if (Clock->PlannedAt && Clock->StartAt >= Clock->PlannedAt && Clock->StartAt - Clock->PlannedAt < RefreshUs / 4)
        FrameClockTrack(&Clock->WakeUs, Clock->StartAt - Clock->PlannedAt);
}

static void
FrameClockLanded()
{
    frame_clock* Clock = &App->FrameClock;
    if (!Clock->SubmitTargetAt)
        return;

    uint64_t RefreshUs = FrameClockRefreshNs() / 1000;
    bool Missed = Clock->LandedAt > Clock->SubmitTargetAt + RefreshUs / 2;
    MetricsEvent(&App->Metrics.Handle, App->Metrics.FlipMissed, Missed ? 1'000'000 : 0);
    if (Clock->Unpaced)
        return;

    if (!Missed) {
        Clock->ExtraUs -= (Clock->ExtraUs + FRAME_MARGIN_RECOVER - 1) / FRAME_MARGIN_RECOVER;
    } else if (Clock->SubmitAt + Clock->BlankingUs + RefreshUs / 2 > Clock->SubmitTargetAt) {
        Clock->ExtraUs = MIN(Clock->ExtraUs + RefreshUs / 16, RefreshUs / 2);
    }
}
