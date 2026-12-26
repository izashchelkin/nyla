static void
MetalBootstrapPool()
{
    rhi->Pool = [[NSAutoreleasePool alloc] init];
}

static void
MetalBootstrapOutput(rhi_init_desc* Config)
{
    (void)Config;
}

static void
MetalFrameRecycle()
{
    [rhi->Pool drain];
    rhi->Pool = [[NSAutoreleasePool alloc] init];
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
