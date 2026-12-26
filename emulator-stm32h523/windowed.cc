static void
UserInit()
{
}

static void
UserMain()
{
    std_args Args = ParseStdArgs();
    const char* Usage = "usage: emulator-stm32h523 <firmware.elf> [--gpio A-I <samples file|->]...";
    ASSERT_ALWAYS(Args.Count >= 2 && Args.Count % 3 == 2, "%s", Usage);

    for (int i = 2; i < Args.Count; i += 3) {
        ASSERT_ALWAYS(!strcmp(Args.Values[i], "--gpio"), "%s", Usage);
        McuConnect(Args.Values[i + 1], Args.Values[i + 2]);
    }

    window_config Window{"emulator-stm32h523", DEBUGGER_WIDTH, DEBUGGER_HEIGHT, false, true};
    WinConfigure(&Window);
    DebugInit(Args.Values[1]);

    bool Shown = false;
    bool Hidden = false;
    bool Dirty = true;
    uint64_t NextFrame = 0;
    uint64_t NextRun = 0;

    for (;;) {
        if (!Dirty) {
            uint64_t Now = GetMonoTimeMicros();
            uint64_t Deadline = UINT64_MAX;
            if (Debugger.Running)
                Deadline = Hidden ? NextRun : MIN(NextRun, NextFrame);

            if (Now < Deadline)
                WinWaitEvents(Now, Deadline, nullptr);
        }

        window_event Event{};
        while (WinPollEvent(&Event)) {
            if (Event.Type == WindowEvent_Quit)
                exit(0);

            if (Event.Type == WindowEvent_Resize)
                RhiTriggerSwapchainRecreate();

            if (Event.Type == WindowEvent_Visibility)
                Hidden = !Event.Visible;

            UiEvent(&Debugger.Ui, &Event);
            Dirty = true;
        }

        if (Debugger.Running) {
            uint64_t Now = GetMonoTimeMicros();
            if (Now >= NextRun) {
                bool CaughtUp = DebugRunFor(DEBUGGER_SLICE_MICROS);
                NextRun = CaughtUp ? Now + DEBUGGER_SLICE_MICROS : 0;
            }

            Dirty |= !Debugger.Running || GetMonoTimeMicros() >= NextFrame;
        }

        if (Hidden)
            Dirty = false;

        if (!Dirty)
            continue;

        Dirty = false;
        NextFrame = GetMonoTimeMicros() + DEBUGGER_FRAME_MICROS;
        rhi_cmdlist Cmd = RhiFrameBegin(&Debugger.Scratch);
        rhi_render_target_view View = RhiGetOutputView();
        if (View) {
            bool Running = Debugger.Running;
            bool Fast = Debugger.Fast;
            rhi_texture Back = RhiGetTextureFromRender(View);
            DebugRender(Cmd, View, Back);
            RhiCmdPresent(Cmd, Back);

            if (Running != Debugger.Running || Fast != Debugger.Fast) {
                NextRun = 0;
                Dirty = true;
            }
        }

        RhiFrameEnd(&Debugger.Scratch);

        if (!Shown) {
            WinShow();
            Shown = true;
        }
    }
}
