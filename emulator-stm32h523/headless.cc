static void
HeadlessCapture(const char* Path, const char* Output, uint64_t Cycles)
{
    window_config Window{"emulator-stm32h523", DEBUGGER_WIDTH, DEBUGGER_HEIGHT, false, false};
    WinConfigure(&Window);
    DebugInit(Path);

    cortexm* Cpu = &Stm32.Cpu;

    while (!Cpu->Halted && Cpu->Cycles < Cycles)
        DebugCycle(false, Cycles);

    if (Cpu->Halted)
        DebugHalted();

    bool Written = DebugCaptureBmp(&Debugger.Scratch, Output, DebugRender);
    ASSERT_ALWAYS(Written, "mcu: cannot write %s", Output);
}

static void
UserInit()
{
}

static void
UserMain()
{
    std_args Args = ParseStdArgs();
    const char* Usage = "usage: emulator-stm32h523-headless <firmware.elf> [--cycles N] [--realtime] [--gpio A-I <samples file|->]... [--capture <out.bmp>]";
    ASSERT_ALWAYS(Args.Count >= 2, "%s", Usage);

    uint64_t Cycles = (uint64_t)1 << 40;
    const char* Capture = nullptr;
    bool Realtime = false;

    for (int i = 2; i < Args.Count; ++i) {
        if (!strcmp(Args.Values[i], "--realtime")) {
            Realtime = true;
            continue;
        }

        ASSERT_ALWAYS(i + 1 < Args.Count, "%s", Usage);

        if (!strcmp(Args.Values[i], "--cycles")) {
            Cycles = strtoull(Args.Values[++i], nullptr, 10);
            continue;
        }

        if (!strcmp(Args.Values[i], "--capture")) {
            Capture = Args.Values[++i];
            continue;
        }

        ASSERT_ALWAYS(!strcmp(Args.Values[i], "--gpio") && i + 2 < Args.Count, "%s", Usage);
        McuConnect(Args.Values[i + 1], Args.Values[i + 2]);
        i += 2;
    }

    if (Capture) {
        HeadlessCapture(Args.Values[1], Capture, Cycles);
        exit(0);
    }

    alloc Alloc = AllocAlloc(64 << 20);
    bool Loaded = McuLoad(&Alloc, Args.Values[1]);
    ASSERT_ALWAYS(Loaded, "mcu: cannot load %s", Args.Values[1]);

    if (!McuRun(Cycles, Realtime)) {
        LOG("mcu: cycle limit %" PRIu64 " reached at pc %08x", Cycles, Stm32.Cpu.R[15]);
        exit(4);
    }

    exit(Stm32.Cpu.ExitCode);
}
