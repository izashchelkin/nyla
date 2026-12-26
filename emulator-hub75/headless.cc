static void
UserInit()
{
}

static void
UserMain()
{
    std_args Args = ParseStdArgs();
    ASSERT_ALWAYS(Args.Count >= 2, "usage: <mcu> --gpio B - | emulator-hub75-headless <capture.bmp> [--width N] [--colors N]");

    EmulatorInit(Args.Count - 1, Args.Values + 1, 16, 16 * HUB75_MAX_WIDTH);

    while (EmulatorRead()) {
    }

    ASSERT_ALWAYS(Emulator.Refreshes, "hub75: the stream held no complete refresh");

    bool Written = DebugCaptureBmp(&Emulator.Scratch, Args.Values[1], EmulatorRender);
    ASSERT_ALWAYS(Written, "hub75: cannot write %s", Args.Values[1]);
}
