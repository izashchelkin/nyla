#define RHI_VSYNC_VALID_US 1000000
#define RHI_VSYNC_VARIABLE_REFRESHES 2
#define RHI_LATENCY_MARGIN_MIN_US 250
#define RHI_LATENCY_DECAY 32
#define RHI_LATENCY_RECOVER 64

static uint64_t
RhiLatencyVsync(uint64_t Vsync, uint64_t RefreshNs, uint64_t After, uint64_t Earliest)
{
    DASSERT(RefreshNs);
    uint64_t Time = After ? MAX(Earliest, After + RefreshNs / 2000) : Earliest;
    if (Time <= Vsync)
        return Vsync;

    uint64_t Elapsed = (Time - 1 - Vsync) * 1000;

    return Vsync + (Elapsed / RefreshNs + 1) * RefreshNs / 1000;
}

static void
RhiLatencyTrack(uint64_t* Estimate, uint64_t Value)
{
    if (Value > *Estimate) {
        *Estimate = Value;
    } else {
        *Estimate -= (*Estimate - Value) / RHI_LATENCY_DECAY;
    }
}

static uint64_t
RhiLatencyUpdate(rhi_latency* L)
{
    uint64_t Now = GetMonoTimeMicros();
    rhi_timing Timing = RhiGetTiming();
    uint64_t RefreshUs = Timing.RefreshNs / 1000;
    uint64_t DisplayedAt = Timing.DisplayedAt ? Timing.DisplayedAt : Timing.VsyncAt - Timing.DisplayLag * RefreshUs;
    bool Submitted = L->Processed != Timing.Submitted;
    L->Processed = Timing.Submitted;
    L->RefreshNs = Timing.RefreshNs;

    if (Submitted) {
        uint64_t Gpu = Timing.QueuedAt ? Timing.SubmitAt - Timing.QueuedAt : Timing.GpuFrameNs / 1000;
        RhiLatencyTrack(&L->Info.GpuUs, MIN(Gpu, RefreshUs));
        L->LastVsync = (L->Flags & RHI_LATENCY_TARGETED) ? L->Info.VsyncAt : 0;

        uint64_t Pending = Timing.Submitted - Timing.DisplayedFrame;
        if (L->LastVsync && Timing.SubmitWaitUs && Timing.DisplayedFrame && Pending < RHI_LATENCY_TARGETS) {
            uint64_t Possible = DisplayedAt + Pending * RefreshUs;
            if (Possible > L->LastVsync + RefreshUs / 2)
                L->LastVsync = Possible;
        }

        rhi_latency_target* Target = L->Targets + Timing.Submitted % RHI_LATENCY_TARGETS;
        Target->Frame = Timing.Submitted;
        Target->VsyncAt = L->LastVsync;
        Target->SubmitAt = Timing.SubmitAt;
    }

    rhi_latency_target* Shown = L->Targets + Timing.DisplayedFrame % RHI_LATENCY_TARGETS;
    if (Timing.DisplayedFrame != L->SeenFrame && Shown->Frame == Timing.DisplayedFrame && Shown->VsyncAt) {
        ++L->Info.Checked;
        if (DisplayedAt > Shown->VsyncAt + RefreshUs / 2) {
            ++L->Info.Missed;
            L->Info.MissedFrame = Timing.DisplayedFrame;

            if (Shown->SubmitAt + RefreshUs / 2 > Shown->VsyncAt)
                L->ExtraUs = MIN(L->ExtraUs + RefreshUs / 16, RefreshUs / 2);
        } else {
            L->ExtraUs -= (L->ExtraUs + RHI_LATENCY_RECOVER - 1) / RHI_LATENCY_RECOVER;
        }
    }

    L->SeenFrame = Timing.DisplayedFrame;
    L->AfterVsync = L->LastVsync;

    uint64_t Queued = Timing.Submitted - Timing.DisplayedFrame;
    if (Timing.DisplayedFrame && Queued < RHI_LATENCY_TARGETS)
        L->AfterVsync = MAX(L->AfterVsync, DisplayedAt + Queued * RefreshUs);

    if (Submitted && (L->Flags & RHI_LATENCY_STARTED)) {
        L->Flags &= ~(RHI_LATENCY_STARTED | RHI_LATENCY_TARGETED);
        uint64_t End = Timing.QueuedAt ? Timing.QueuedAt : Timing.SubmitAt;
        uint64_t Cpu = End > L->StartAt ? End - L->StartAt : 0;
        Cpu -= MIN(Cpu, Timing.SubmitWaitUs);
        RhiLatencyTrack(&L->Info.CpuUs, MIN(Cpu, RefreshUs));

        if (L->TargetAt && L->StartAt >= L->TargetAt && L->StartAt - L->TargetAt < RefreshUs / 4)
            RhiLatencyTrack(&L->Info.WakeUs, L->StartAt - L->TargetAt);
    }

    L->Info.MarginUs = MAX((uint64_t)RHI_LATENCY_MARGIN_MIN_US, RefreshUs / 20) + L->ExtraUs;
    L->Info.LeadUs = L->Info.WakeUs + L->Info.CpuUs + L->Info.GpuUs + L->Info.MarginUs;
    uint64_t ValidUs = Timing.VariableRefresh ? RefreshUs * RHI_VSYNC_VARIABLE_REFRESHES : RHI_VSYNC_VALID_US;
    L->Info.Synced = Timing.VsyncAt && Timing.VsyncAt <= Now && Now - Timing.VsyncAt < ValidUs;

    return L->Info.Synced ? Timing.VsyncAt : 0;
}

static void
RhiSetLowLatency(bool Enabled)
{
    if (Enabled) {
        RhiState->Latency.Flags |= RHI_LATENCY_LOW;
    } else {
        RhiState->Latency.Flags &= ~RHI_LATENCY_LOW;
    }
}

static uint64_t
RhiLatencyStartAt(uint64_t ReadyAt)
{
    rhi_latency* L = &RhiState->Latency;
    uint64_t Vsync = RhiLatencyUpdate(L);
    if (!(L->Flags & RHI_LATENCY_LOW) || !Vsync)
        return 0;

    uint64_t Lead = L->Info.LeadUs;

    return RhiLatencyVsync(Vsync, L->RefreshNs, L->AfterVsync, ReadyAt + Lead) - Lead;
}

static void
RhiLatencyFrameStart(uint64_t TargetAt, uint64_t StartAt)
{
    rhi_latency* L = &RhiState->Latency;
    uint64_t Vsync = RhiLatencyUpdate(L);
    uint64_t Reserve = L->Info.GpuUs + L->Info.MarginUs;
    L->Flags |= RHI_LATENCY_STARTED;
    L->TargetAt = TargetAt;
    L->StartAt = StartAt;

    if (Vsync) {
        L->Flags |= RHI_LATENCY_TARGETED;
        L->Info.VsyncAt = RhiLatencyVsync(Vsync, L->RefreshNs, L->AfterVsync, StartAt + L->Info.CpuUs + Reserve);
    } else {
        L->Flags &= ~RHI_LATENCY_TARGETED;
        L->Info.VsyncAt = StartAt + L->RefreshNs / 1000;
    }

    L->Info.DeadlineAt = L->Info.VsyncAt - Reserve;
}

static void
RhiLatencySleep()
{
    uint64_t Now = GetMonoTimeMicros();
    uint64_t Target = RhiLatencyStartAt(Now);
    if (Target > Now)
        SleepMicros(Target - Now);

    RhiLatencyFrameStart(Target > Now ? Target : 0, GetMonoTimeMicros());
}

static rhi_latency_info
RhiGetLatencyInfo()
{
    RhiLatencyUpdate(&RhiState->Latency);

    return RhiState->Latency.Info;
}
