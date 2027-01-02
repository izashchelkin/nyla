static void
UserInit1()
{
    App = PUSH_ALLOC(&PermanentAlloc, emulator, 1);

    std_args Args = ParseStdArgs();
    ASSERT_ALWAYS(Args.Count >= 2, "usage: <mcu> --gpio B - | emulator-hub75-headless <capture.bmp> [--width N] [--colors N]");
    EmulatorOpen(Args.Count - 1, Args.Values + 1, 16, 16 * HUB75_MAX_WIDTH);
}

static void
UserInit2()
{
    EmulatorInit();
}

static void
UserMain()
{
    while (EmulatorRead()) {
    }

    ASSERT_ALWAYS(App->Refreshes, "hub75: the stream held no complete refresh");

    std_args Args = ParseStdArgs();
    bool Written = DebugCaptureBmp(&App->Scratch, Args.Values[1], EmulatorRender);
    ASSERT_ALWAYS(Written, "hub75: cannot write %s", Args.Values[1]);
}
