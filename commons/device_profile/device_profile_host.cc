static device_limits
DeviceGetLimits()
{
    return device_limits{0};
}

static uint64_t
DeviceGetSaveBudget()
{
    return 0;
}

static device_display
DeviceGetDisplay()
{
    return device_display{0, 0};
}

static device_graphics_limits
DeviceGetGraphicsLimits()
{
    return device_graphics_limits{true, 0};
}
