static void
UserInit1()
{
    App = PUSH_ALLOC(&PermanentAlloc, debugger, 1);

    std_args Args = ParseStdArgs();
    const char* Usage = "usage: emulator-stm32h523-headless <firmware.elf> [--cycles N] [--realtime] [--gpio A-I <samples file|->]... [--capture <out.bmp>]";
    ASSERT_ALWAYS(Args.Count >= 2, "%s", Usage);

    App->Cycles = (uint64_t)1 << 40;

    for (int i = 2; i < Args.Count; ++i) {
        if (!strcmp(Args.Values[i], "--realtime")) {
            App->Realtime = true;
            continue;
        }

        ASSERT_ALWAYS(i + 1 < Args.Count, "%s", Usage);

        if (!strcmp(Args.Values[i], "--cycles")) {
            App->Cycles = strtoull(Args.Values[++i], nullptr, 10);
            continue;
        }

        if (!strcmp(Args.Values[i], "--capture")) {
            App->Capture = Args.Values[++i];
            continue;
        }

        ASSERT_ALWAYS(!strcmp(Args.Values[i], "--gpio") && i + 2 < Args.Count, "%s", Usage);
        McuConnect(Args.Values[i + 1], Args.Values[i + 2]);
        i += 2;
    }

    if (App->Capture) {
        DebugOpen(Args.Values[1]);
        return;
    }

    alloc Alloc = AllocAlloc(64 << 20);
    bool Loaded = McuLoad(&Alloc, Args.Values[1]);
    ASSERT_ALWAYS(Loaded, "mcu: cannot load %s", Args.Values[1]);
}

static void
UserInit2()
{
    if (!App->Capture)
        return;

    window_config Window{"emulator-stm32h523", DEBUGGER_WIDTH, DEBUGGER_HEIGHT, false, false};
    WinConfigure(&Window);
    DebugInit();
}

static void
UserMain()
{
    if (App->Capture) {
        cortexm* Cpu = &Stm32.Cpu;
        while (!Cpu->Halted && Cpu->Cycles < App->Cycles)
            DebugCycle(false, App->Cycles);

        if (Cpu->Halted)
            DebugHalted();

        bool Written = DebugCaptureBmp(&App->Scratch, App->Capture, DebugRender);
        ASSERT_ALWAYS(Written, "mcu: cannot write %s", App->Capture);
        exit(0);
    }

    if (!McuRun(App->Cycles, App->Realtime)) {
        LOG("mcu: cycle limit %" PRIu64 " reached at pc %08x", App->Cycles, Stm32.Cpu.R[15]);
        exit(4);
    }

    exit(Stm32.Cpu.ExitCode);
}
