#if defined(__AVX__) || defined(__AVX2__) || defined(__AVX512F__) || defined(__ARM_FEATURE_SVE) || defined(__ARM_FEATURE_SME)
#error Switch1 device profile requires SIMD no wider than 128 bits
#endif

static device_limits
DeviceGetLimits()
{
    return device_limits{(uint64_t)2560 << 20};
}

static uint64_t
DeviceGetSaveBudget()
{
    return (uint64_t)4 << 20;
}

static device_display
DeviceGetDisplay()
{
    return device_display{1280, 720};
}

static device_graphics_limits
DeviceGetGraphicsLimits()
{
    return device_graphics_limits{false, 16384};
}
