#define FRAME_IDLE_REFRESHES 4
#define FRAME_GPU_WARN_PERCENT 75

static void
FrameMetricsDeclare(frame_metrics* Frame)
{
    metrics* M = &Frame->Metrics;
    Frame->Interval = MetricsDeclare(M, "frame.interval", MetricsKind_Event, MetricsUnit_Nanoseconds);
    Frame->IntervalRef = MetricsDeclare(M, "frame.interval.ref", MetricsKind_Gauge, MetricsUnit_Nanoseconds);
    Frame->Slack = MetricsDeclare(M, "frame.slack", MetricsKind_Event, MetricsUnit_Nanoseconds);
    Frame->SlackError = MetricsDeclare(M, "frame.slack.error", MetricsKind_Gauge, MetricsUnit_Nanoseconds);
    Frame->Wake = MetricsDeclare(M, "frame.wake", MetricsKind_Event, MetricsUnit_Nanoseconds);
    Frame->Pre = MetricsDeclare(M, "frame.pre", MetricsKind_Event, MetricsUnit_Nanoseconds);
    Frame->Vsync = MetricsDeclare(M, "frame.vsync", MetricsKind_Event, MetricsUnit_Nanoseconds);
    Frame->Block = MetricsDeclare(M, "frame.block", MetricsKind_Event, MetricsUnit_Nanoseconds);
    Frame->Work = MetricsDeclare(M, "frame.work", MetricsKind_Event, MetricsUnit_Nanoseconds);
    Frame->Submit = MetricsDeclare(M, "frame.submit", MetricsKind_Event, MetricsUnit_Nanoseconds);
    Frame->Gpu = MetricsDeclare(M, "frame.gpu", MetricsKind_Event, MetricsUnit_Nanoseconds);
    Frame->GpuWarn = MetricsDeclare(M, "frame.gpu.warn", MetricsKind_Gauge, MetricsUnit_Nanoseconds);
    Frame->Lead = MetricsDeclare(M, "latency.lead", MetricsKind_Event, MetricsUnit_Nanoseconds);
    Frame->Margin = MetricsDeclare(M, "latency.margin", MetricsKind_Event, MetricsUnit_Nanoseconds);
    Frame->Paint = MetricsDeclare(M, "frame.paint", MetricsKind_Event, MetricsUnit_Count);
    Frame->Frames = MetricsDeclare(M, "frames", MetricsKind_Counter, MetricsUnit_Count);
    Frame->Late = MetricsDeclare(M, "frames.late", MetricsKind_Counter, MetricsUnit_Count);
    Frame->Missed = MetricsDeclare(M, "frames.missed", MetricsKind_Counter, MetricsUnit_Count);
    Frame->Deferred = MetricsDeclare(M, "frames.deferred", MetricsKind_Counter, MetricsUnit_Count);
    Frame->Reused = MetricsDeclare(M, "frames.reused", MetricsKind_Counter, MetricsUnit_Count);
}

static void
FrameMetricsOpen(frame_metrics* Frame)
{
    MetricsOpen(&Frame->Metrics, "nyla-term");
    FrameMetricsDeclare(Frame);
}

static void
FrameMetricsRecord(frame_metrics* Frame, uint64_t Start, uint64_t WorkStart, uint64_t SubmitStart, uint64_t Wake,
                   uint64_t Wait, uint64_t Deadline, uint32_t Paint, bool Reused, bool Deferred)
{
    metrics* M = &Frame->Metrics;
    rhi_latency_info Latency = RhiGetLatencyInfo();
    rhi_timing Timing = RhiGetTiming();
    uint64_t End = GetMonoTimeMicros();
    uint64_t At = GetMonoTimeNanos();

    uint64_t Missed = Latency.Missed - Frame->LastMissed;
    Frame->LastMissed = Latency.Missed;

    uint64_t Interval = Frame->LastStart ? Start - Frame->LastStart : 0;
    Frame->LastStart = Start;

    int64_t Pre = (int64_t)(Start - Wait - WorkStart);
    int64_t Vsync = (int64_t)MinU64((uint64_t)Timing.PresentWaitUs, Wait);
    int64_t Submit = (int64_t)(End - SubmitStart);
    int64_t Work = (int64_t)(End - WorkStart - Wait) - Pre - Submit;
    int64_t Slack = (int64_t)Deadline - (int64_t)(Timing.QueuedAt ? Timing.QueuedAt : Timing.SubmitAt);

    if (Interval && Interval < Timing.RefreshNs / 1000 * FRAME_IDLE_REFRESHES)
        MetricsEventAt(M, Frame->Interval, At, (int64_t)Interval * 1000);

    MetricsSet(M, Frame->IntervalRef, (int64_t)Timing.RefreshNs);
    MetricsSet(M, Frame->SlackError, 0);
    MetricsSet(M, Frame->GpuWarn, (int64_t)(Timing.RefreshNs * FRAME_GPU_WARN_PERCENT / 100));
    MetricsEventAt(M, Frame->Slack, At, Slack * 1000);
    MetricsEventAt(M, Frame->Wake, At, (int64_t)Wake * 1000);
    MetricsEventAt(M, Frame->Pre, At, Pre * 1000);
    MetricsEventAt(M, Frame->Vsync, At, Vsync * 1000);
    MetricsEventAt(M, Frame->Block, At, ((int64_t)Wait - Vsync) * 1000);
    MetricsEventAt(M, Frame->Work, At, Work * 1000);
    MetricsEventAt(M, Frame->Submit, At, Submit * 1000);
    MetricsEventAt(M, Frame->Gpu, At, (int64_t)(Timing.GpuFrameNs / 1000) * 1000);
    MetricsEventAt(M, Frame->Lead, At, (int64_t)Latency.LeadUs * 1000);
    MetricsEventAt(M, Frame->Margin, At, (int64_t)Latency.MarginUs * 1000);
    MetricsEventAt(M, Frame->Paint, At, Paint);

    MetricsAdd(M, Frame->Frames, 1);
    MetricsAdd(M, Frame->Late, Slack < 0);
    MetricsAdd(M, Frame->Missed, Missed);
    MetricsAdd(M, Frame->Deferred, Deferred);
    MetricsAdd(M, Frame->Reused, Reused);
}
