static void
MetalBootstrapPool()
{
    RhiState->Pool = [[NSAutoreleasePool alloc] init];
}

static void
MetalBootstrapOutput(rhi_init_desc* Config)
{
    (void)Config;
}

static void
MetalFrameRecycle()
{
    [RhiState->Pool drain];
    RhiState->Pool = [[NSAutoreleasePool alloc] init];
}

static void
MetalFrameAcquire()
{
}

static void
MetalFramePresent(rhi_cmdlist Cmd)
{
    (void)Cmd;
}
