struct frame_metrics
{
    metrics  Metrics;
    uint64_t LastStart;
    uint64_t LastMissed;
    uint32_t Interval;
    uint32_t IntervalRef;
    uint32_t Slack;
    uint32_t SlackError;
    uint32_t Wake;
    uint32_t Pre;
    uint32_t Vsync;
    uint32_t Block;
    uint32_t Work;
    uint32_t Submit;
    uint32_t Gpu;
    uint32_t GpuWarn;
    uint32_t Lead;
    uint32_t Margin;
    uint32_t Paint;
    uint32_t Frames;
    uint32_t Late;
    uint32_t Missed;
    uint32_t Deferred;
    uint32_t Reused;
};
