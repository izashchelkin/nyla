#define EMULATOR_FRAME_MICROS 16000

static void
EmulatorReader(void* Userdata)
{
    while (EmulatorRead()) {
    }
}

static void
PanelInput(window_event* Event)
{
    static mouse_button Drag;
    static float2 Previous;
    panel_camera* Camera = &Emulator.Camera;

    if (Event->Type == WindowEvent_KeyDown) {
        if (Event->Key == Key_Home)
            *Camera = DefaultCamera;

        if (Event->Key == Key_F)
            *Camera = panel_camera{0, 0, 1, float2{}};
    } else if (Event->Type == WindowEvent_MouseDown) {
        Drag = Event->Mouse.Button;
        Previous = float2{(float)Event->Mouse.x, (float)Event->Mouse.y};
    } else if (Event->Type == WindowEvent_MouseUp || (Event->Type == WindowEvent_Focus && !Event->Focused)) {
        Drag = MouseButton_None;
    } else if (Event->Type == WindowEvent_MouseWheel || (Event->Type == WindowEvent_MouseMove && Drag)) {
        uint32_t Width, Height;
        WinGetSize(&Width, &Height);
        if (!Width || !Height)
            return;

        float2 Size{(float)Width, (float)Height};
        float2 Mouse{(float)Event->Mouse.x, (float)Event->Mouse.y};
        if (Event->Type == WindowEvent_MouseWheel) {
            float Next = Camera->Zoom * powf(1.2f, (float)Event->Mouse.Wheel);
            Next = CLAMP(Next, MIN_ZOOM, MAX_ZOOM);
            float2 Anchor = Mouse / Size - float2{0.5f, 0.5f};
            Camera->Pan = Anchor + (Camera->Pan - Anchor) * (Next / Camera->Zoom);
            Camera->Zoom = Next;
        } else {
            float2 Delta = (Mouse - Previous) / Size;
            Previous = Mouse;
            if (Drag == MouseButton_Left) {
                Camera->Yaw = CLAMP(Camera->Yaw - 140 * Delta.x, -MAX_YAW, MAX_YAW);
                Camera->Tilt = CLAMP(Camera->Tilt + 140 * Delta.y, -MAX_TILT, MAX_TILT);
            } else {
                Camera->Pan += Delta;
            }
        }
    }
}

static void
UserInit()
{
}

static void
UserMain()
{
    std_args Args = ParseStdArgs();
    EmulatorInit(Args.Count, Args.Values, 14, 1536);
    ThreadInit(&Emulator.Reader, EmulatorReader, nullptr);

    bool Shown = false;
    bool Dirty = true;
    uint64_t Drawn = 0;

    for (;;) {
        if (!Dirty) {
            uint64_t Now = GetMonoTimeMicros();
            WinWaitEvents(Now, Now + EMULATOR_FRAME_MICROS, nullptr);
        }

        window_event Event{};
        while (WinPollEvent(&Event)) {
            if (Event.Type == WindowEvent_Quit || (Event.Type == WindowEvent_KeyDown && Event.Key == Key_Escape))
                exit(0);

            if (Event.Type == WindowEvent_Resize)
                RhiTriggerSwapchainRecreate();

            PanelInput(&Event);
            Dirty = true;
        }

        MutexLock(&Emulator.Mutex);
        uint64_t Refreshes = Emulator.Refreshes;
        MutexUnlock(&Emulator.Mutex);

        Dirty |= Refreshes != Drawn;
        if (!Dirty)
            continue;

        Dirty = false;
        Drawn = Refreshes;
        rhi_cmdlist Cmd = RhiFrameBegin(&Emulator.Scratch);
        rhi_render_target_view View = RhiGetOutputView();
        if (View) {
            rhi_texture Back = RhiGetTextureFromRender(View);
            EmulatorRender(Cmd, View, Back);
            RhiCmdPresent(Cmd, Back);
        }

        RhiFrameEnd(&Emulator.Scratch);

        if (!Shown) {
            WinShow();
            Shown = true;
        }
    }
}
