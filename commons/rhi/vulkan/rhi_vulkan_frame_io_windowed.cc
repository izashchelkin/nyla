static void
VulkanFrameAcquire()
{
    VulkanAcquireWaylandOutput();
}

static void
VulkanFramePresent()
{
    if (rhi->Flags & State_SwapchainUsable)
        VulkanPresentWaylandOutput();
}
