static void
VulkanFrameAcquire()
{
    VulkanAcquireWaylandOutput();
}

static void
VulkanFramePresent()
{
    if (RhiState->Flags & State_SwapchainUsable)
        VulkanPresentWaylandOutput();
}
