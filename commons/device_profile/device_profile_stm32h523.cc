#define DEVICE_VECTORS 160

static device_limits
DeviceGetLimits()
{
    return device_limits{(uint64_t)256 << 10};
}
