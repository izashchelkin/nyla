#define FRAME_IDLE_REFRESHES 4

struct frontend_metrics
{
    metrics  Metrics;
    uint64_t LastStart;
    uint64_t LastMissed;
    uint32_t Interval;
    uint32_t IntervalRef;
    uint32_t Slack;
    uint32_t Wake;
    uint32_t Pre;
    uint32_t Vsync;
    uint32_t Block;
    uint32_t Work;
    uint32_t Submit;
    uint32_t Gpu;
    uint32_t Lead;
    uint32_t Margin;
    uint32_t Paint;
    uint32_t Frames;
    uint32_t Late;
    uint32_t Missed;
    uint32_t Deferred;
    uint32_t Reused;
};

static frontend_metrics FrontMetrics;

static void
FrameMetricsDeclare()
{
    metrics* M = &FrontMetrics.Metrics;
    FrontMetrics.Interval = MetricsDeclare(M, "frame.interval", MetricsKind_Event, MetricsUnit_Nanoseconds);
    FrontMetrics.IntervalRef = MetricsDeclare(M, "frame.interval.ref", MetricsKind_Gauge, MetricsUnit_Nanoseconds);
    FrontMetrics.Slack = MetricsDeclare(M, "frame.slack", MetricsKind_Event, MetricsUnit_Nanoseconds);
    FrontMetrics.Wake = MetricsDeclare(M, "frame.wake", MetricsKind_Event, MetricsUnit_Nanoseconds);
    FrontMetrics.Pre = MetricsDeclare(M, "frame.pre", MetricsKind_Event, MetricsUnit_Nanoseconds);
    FrontMetrics.Vsync = MetricsDeclare(M, "frame.vsync", MetricsKind_Event, MetricsUnit_Nanoseconds);
    FrontMetrics.Block = MetricsDeclare(M, "frame.block", MetricsKind_Event, MetricsUnit_Nanoseconds);
    FrontMetrics.Work = MetricsDeclare(M, "frame.work", MetricsKind_Event, MetricsUnit_Nanoseconds);
    FrontMetrics.Submit = MetricsDeclare(M, "frame.submit", MetricsKind_Event, MetricsUnit_Nanoseconds);
    FrontMetrics.Gpu = MetricsDeclare(M, "frame.gpu", MetricsKind_Event, MetricsUnit_Nanoseconds);
    FrontMetrics.Lead = MetricsDeclare(M, "latency.lead", MetricsKind_Event, MetricsUnit_Nanoseconds);
    FrontMetrics.Margin = MetricsDeclare(M, "latency.margin", MetricsKind_Event, MetricsUnit_Nanoseconds);
    FrontMetrics.Paint = MetricsDeclare(M, "frame.paint", MetricsKind_Event, MetricsUnit_Count);
    FrontMetrics.Frames = MetricsDeclare(M, "frames", MetricsKind_Counter, MetricsUnit_Count);
    FrontMetrics.Late = MetricsDeclare(M, "frames.late", MetricsKind_Counter, MetricsUnit_Count);
    FrontMetrics.Missed = MetricsDeclare(M, "frames.missed", MetricsKind_Counter, MetricsUnit_Count);
    FrontMetrics.Deferred = MetricsDeclare(M, "frames.deferred", MetricsKind_Counter, MetricsUnit_Count);
    FrontMetrics.Reused = MetricsDeclare(M, "frames.reused", MetricsKind_Counter, MetricsUnit_Count);
}

static void
FrameMetricsOpen()
{
#if defined(NYLA_HEADLESS)
    MetricsDisable(&FrontMetrics.Metrics);
#else
    MetricsOpen(&FrontMetrics.Metrics, "nyla-term");
#endif
    FrameMetricsDeclare();
}

static void
FrameMetricsRecord(uint64_t Start, uint64_t WorkStart, uint64_t SubmitStart, uint64_t Wake, uint64_t Wait, uint64_t Deadline,
                   uint32_t Paint, bool Reused, bool Deferred)
{
    metrics* M = &FrontMetrics.Metrics;
    rhi_latency_info Latency = RhiGetLatencyInfo();
    rhi_timing Timing = RhiGetTiming();
    uint64_t End = GetMonoTimeMicros();
    uint64_t At = GetMonoTimeNanos();

    uint64_t Missed = Latency.Missed - FrontMetrics.LastMissed;
    FrontMetrics.LastMissed = Latency.Missed;

    uint64_t Interval = FrontMetrics.LastStart ? Start - FrontMetrics.LastStart : 0;
    FrontMetrics.LastStart = Start;

    int64_t Pre = (int64_t)(Start - Wait - WorkStart);
    int64_t Vsync = (int64_t)MinU64((uint64_t)Timing.PresentWaitUs, Wait);
    int64_t Submit = (int64_t)(End - SubmitStart);
    int64_t Work = (int64_t)(End - WorkStart - Wait) - Pre - Submit;
    int64_t Slack = (int64_t)Deadline - (int64_t)End;

    if (Interval && Interval < Timing.RefreshNs / 1000 * FRAME_IDLE_REFRESHES)
        MetricsEventAt(M, FrontMetrics.Interval, At, (int64_t)Interval * 1000);

    MetricsSet(M, FrontMetrics.IntervalRef, (int64_t)Timing.RefreshNs);
    MetricsEventAt(M, FrontMetrics.Slack, At, Slack * 1000);
    MetricsEventAt(M, FrontMetrics.Wake, At, (int64_t)Wake * 1000);
    MetricsEventAt(M, FrontMetrics.Pre, At, Pre * 1000);
    MetricsEventAt(M, FrontMetrics.Vsync, At, Vsync * 1000);
    MetricsEventAt(M, FrontMetrics.Block, At, ((int64_t)Wait - Vsync) * 1000);
    MetricsEventAt(M, FrontMetrics.Work, At, Work * 1000);
    MetricsEventAt(M, FrontMetrics.Submit, At, Submit * 1000);
    MetricsEventAt(M, FrontMetrics.Gpu, At, (int64_t)(Timing.GpuFrameNs / 1000) * 1000);
    MetricsEventAt(M, FrontMetrics.Lead, At, (int64_t)Latency.LeadUs * 1000);
    MetricsEventAt(M, FrontMetrics.Margin, At, (int64_t)Latency.MarginUs * 1000);
    MetricsEventAt(M, FrontMetrics.Paint, At, Paint);

    MetricsAdd(M, FrontMetrics.Frames, 1);
    MetricsAdd(M, FrontMetrics.Late, Slack < 0);
    MetricsAdd(M, FrontMetrics.Missed, Missed);
    MetricsAdd(M, FrontMetrics.Deferred, Deferred);
    MetricsAdd(M, FrontMetrics.Reused, Reused);
}
