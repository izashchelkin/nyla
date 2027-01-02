struct device_limits
{
    uint64_t MemoryBudget;
};

struct device_display
{
    uint32_t Width;
    uint32_t Height;
};

struct device_graphics_limits
{
    bool     RayQuery;
    uint32_t MaxTextureSize;
};
