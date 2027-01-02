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
    panel_camera* Camera = &App->Camera;

    if (Event->Type == WindowEvent_KeyDown) {
        if (Event->Key == Key_Home)
            *Camera = DefaultCamera;

        if (Event->Key == Key_F)
            *Camera = panel_camera{0, 0, 1, float2{}};
    } else if (Event->Type == WindowEvent_MouseDown) {
        App->Drag = Event->Mouse.Button;
        App->DragPosition = float2{(float)Event->Mouse.x, (float)Event->Mouse.y};
    } else if (Event->Type == WindowEvent_MouseUp || (Event->Type == WindowEvent_Focus && !Event->Focused)) {
        App->Drag = MouseButton_None;
    } else if (Event->Type == WindowEvent_MouseWheel || (Event->Type == WindowEvent_MouseMove && App->Drag)) {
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
            float2 Delta = (Mouse - App->DragPosition) / Size;
            App->DragPosition = Mouse;
            if (App->Drag == MouseButton_Left) {
                Camera->Yaw = CLAMP(Camera->Yaw - 140 * Delta.x, -MAX_YAW, MAX_YAW);
                Camera->Tilt = CLAMP(Camera->Tilt + 140 * Delta.y, -MAX_TILT, MAX_TILT);
            } else {
                Camera->Pan += Delta;
            }
        }
    }
}

static void
UserInit1()
{
    App = PUSH_ALLOC(&PermanentAlloc, emulator, 1);

    std_args Args = ParseStdArgs();
    EmulatorOpen(Args.Count, Args.Values, 14, 1536);
}

static void
UserInit2()
{
    EmulatorInit();
}

static void
UserMain()
{
    ThreadInit(&App->Reader, EmulatorReader, nullptr);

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

        MutexLock(&App->Mutex);
        uint64_t Refreshes = App->Refreshes;
        MutexUnlock(&App->Mutex);

        Dirty |= Refreshes != Drawn;
        if (!Dirty)
            continue;

        Dirty = false;
        Drawn = Refreshes;
        rhi_cmdlist Cmd = RhiFrameBegin(&App->Scratch);
        rhi_render_target_view View = RhiGetOutputView();
        if (View) {
            rhi_texture Back = RhiGetTextureFromRender(View);
            EmulatorRender(Cmd, View, Back);
            RhiCmdPresent(Cmd, Back);
        }

        RhiFrameEnd(&App->Scratch);

        if (!Shown) {
            WinShow();
            Shown = true;
        }
    }
}
