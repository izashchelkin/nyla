static void
UiSetNavInput(ui_context* Ui, float2 Direction, bool Accept, bool Cancel)
{
    Ui->NavInput = Direction;
    Ui->NavAccept = Accept;
    Ui->NavCancel = Cancel;
}

static void
UiSaveSettings(ui_context* Ui, const char* Path)
{
    FILE* File = fopen(Path, "wb");
    if (!File)
        return;

    fprintf(File, "nyla_ui 1\n");

    for (uint32_t i = 0; i < Ui->WindowsCount; ++i) {
        ui_window_state* W = &Ui->Windows[i];
        if (Ui->WindowKeys[i].LastFrame + 120 < Ui->FrameCount)
            continue;

        fprintf(File, "w %08X %g %g %g %g %d %d\n", Ui->WindowKeys[i].Id, (double)W->Pos.x, (double)W->Pos.y, (double)W->Size.x,
                (double)W->Size.y, W->Open ? 1 : 0, W->Collapsed ? 1 : 0);
    }

    for (uint32_t i = 0; i < Ui->ValuesCount; ++i) {
        ui_value_state* V = &Ui->Values[i];
        if (Ui->ValueKeys[i].LastFrame + 120 < Ui->FrameCount)
            continue;

        fprintf(File, "v %08X %d\n", Ui->ValueKeys[i].Id, V->Value);
    }

    for (uint32_t i = 0; i < Ui->TablesCount; ++i) {
        ui_table_state* T = &Ui->Tables[i];
        if (Ui->TableKeys[i].LastFrame + 120 < Ui->FrameCount)
            continue;

        fprintf(File, "t %08X %d", Ui->TableKeys[i].Id, T->Columns);

        for (int c = 0; c < T->Columns; ++c)
            fprintf(File, " %g", (double)T->ColumnW[c]);

        fprintf(File, "\n");
    }

    fclose(File);
}

static void
UiLoadSettings(ui_context* Ui, const char* Path)
{
    FILE* File = fopen(Path, "rb");
    if (!File)
        return;

    char Line[1024];
    char Tag[32];
    char Version[32];

    if (!fgets(Line, sizeof(Line), File)) {
        fclose(File);
        return;
    }

    if (sscanf(Line, "%31s %31s", Tag, Version) != 2) {
        fclose(File);
        return;
    }

    if (strcmp(Tag, "nyla_ui") != 0) {
        fclose(File);
        return;
    }

    while (fgets(Line, sizeof(Line), File)) {
        if (Line[0] == 'w') {
            uint32_t Wid;
            double X, Y, W, H;
            int Open, Collapsed;

            if (sscanf(Line + 2, "%x %lf %lf %lf %lf %d %d", &Wid, &X, &Y, &W, &H, &Open, &Collapsed) != 7)
                continue;

            ui_window_state* State = UiFindWindow(Ui, Wid);

            State->Pos = float2{(float)X, (float)Y};
            State->Size = float2{(float)W, (float)H};
            State->Open = Open != 0;
            State->Collapsed = Collapsed != 0;
            State->PositionSet = true;
        } else if (Line[0] == 'v') {
            uint32_t Vid;
            int Value;

            if (sscanf(Line + 2, "%x %d", &Vid, &Value) != 2)
                continue;

            ui_value_state* State = UiFindValue(Ui, Vid);

            State->Value = Value;
            State->Fresh = false;
        } else if (Line[0] == 't') {
            uint32_t Tid;
            int Columns;
            int Consumed = 0;
            if (sscanf(Line + 2, "%x %d%n", &Tid, &Columns, &Consumed) != 2)
                continue;

            ui_table_state* State = UiFindTable(Ui, Tid);

            State->Columns = Columns < 1 ? 1 : (Columns > UI_MAX_TABLE_COLUMNS ? UI_MAX_TABLE_COLUMNS : Columns);

            const char* At = Line + 2 + Consumed;

            for (int c = 0; c < State->Columns; ++c) {
                double Width;
                int N = 0;
                if (sscanf(At, "%lf%n", &Width, &N) != 1)
                    break;

                State->SetupW[c] = (float)Width;
                At += N;
            }

            State->SetupCount = State->Columns;
        }
    }

    fclose(File);
}

static bool
UiBeginFrame(ui_context* Ui, uint32_t PhysicalWidth, uint32_t PhysicalHeight, float Scale, float2 Origin)
{
    DASSERT(PhysicalWidth && PhysicalHeight, "ui frame requires an output size");

    Ui->PhysicalWidth = PhysicalWidth;
    Ui->PhysicalHeight = PhysicalHeight;
    Ui->Scale = Scale > 0.0f ? Scale : 1.0f;
    Ui->Origin = Origin;
    Ui->VertexCount = 0;
    Ui->IndexCount = 0;
    Ui->HotId = 0;
    Ui->Cursor = float2{};
    Ui->Panel = ui_rect{};
    Ui->Clip = ui_rect{-1000000.0f, -1000000.0f, 2000000.0f, 2000000.0f};
    Ui->ClipDepth = 0;
    Ui->LayoutDepth = 0;
    Ui->ChunkDepth = 0;
    Ui->ChunksCount = 0;
    Ui->FloatDepth = 0;
    Ui->NextPopupPosSet = false;
    Ui->NextPopupSizeSet = false;
    Ui->InTabBar = false;
    Ui->InMenuBar = false;
    Ui->NextWindowPosSet = false;
    Ui->NextWindowSizeSet = false;
    Ui->FrameActive = true;
    Ui->WantsKeyboard = false;
    Ui->WantsMouse = false;
    Ui->NextItemWidth = 0.0f;
    Ui->ScrollDepth = 0;
    Ui->DisabledDepth = 0;
    Ui->WrapPos = 0.0f;
    Ui->WrapDepth = 0;
    Ui->ItemWidthDepth = 0;
    Ui->GroupDepth = 0;
    Ui->TreeDepth = 0;
    Ui->TableDepth = 0;
    Ui->CurrentTable = nullptr;
    Ui->ColumnsDepth = 0;
    Ui->NextItemOpenSet = false;
    Ui->AlignTextBaseline = false;

    memset(&Ui->Layout, 0, sizeof(Ui->Layout));
    Ui->Layout.ContentMin = Ui->Layout.ContentMax = Ui->Layout.MaxPos = float2{};
    Ui->Layout.LineStartX = 0.0f;
    Ui->Layout.LineTop = 0.0f;

    Ui->IdStackCount = 1;
    Ui->IdStack[0] = 0x811C9DC5u;

    Ui->PrevNavOrderCount = Ui->NavOrderCount;
    memcpy(Ui->PrevNavOrder, Ui->NavOrder, (size_t)Ui->NavOrderCount * sizeof(uint32_t));
    Ui->NavOrderCount = 0;

    if (Ui->MousePressed[UiMouse_Left] || Ui->MousePressed[UiMouse_Right] || Ui->MousePressed[UiMouse_Middle])
        Ui->NavId = 0;

    if (Ui->KeyPressed[Key_Tab] && Ui->PrevNavOrderCount > 0) {
        int Current = -1;

        for (uint32_t i = 0; i < Ui->PrevNavOrderCount; ++i) {
            if (Ui->PrevNavOrder[i] == Ui->NavId)
                Current = (int)i;
        }

        int Next = Ui->Keys[Key_LeftShift] || Ui->Keys[Key_RightShift] ? Current - 1 : Current + 1;
        if (Next < 0)
            Next = (int)Ui->PrevNavOrderCount - 1;

        if (Next >= (int)Ui->PrevNavOrderCount)
            Next = 0;

        Ui->NavId = Ui->PrevNavOrder[Next];
    }

    if (Ui->PrevNavOrderCount > 0) {
        float2 Direction = Ui->NavInput;
        bool Active = AbsF32(Direction.x) > 0.5f || AbsF32(Direction.y) > 0.5f;
        if (Active && (!Ui->NavWasActive || Ui->FrameCount - Ui->NavLastMove >= 10)) {
            int Current = -1;

            for (uint32_t i = 0; i < Ui->PrevNavOrderCount; ++i) {
                if (Ui->PrevNavOrder[i] == Ui->NavId)
                    Current = (int)i;
            }

            int Step = (Direction.x < -0.5f || Direction.y < -0.5f) ? -1 : 1;
            int Next = Current + Step;
            if (Next < 0)
                Next = (int)Ui->PrevNavOrderCount - 1;

            if (Next >= (int)Ui->PrevNavOrderCount)
                Next = 0;

            Ui->NavId = Ui->PrevNavOrder[Next];
            Ui->NavLastMove = Ui->FrameCount;
        }

        Ui->NavWasActive = Active;
    }

    float W = (float)PhysicalWidth;
    float H = (float)PhysicalHeight;

    Ui->Draw.Projection.Cols[0] = float4{2.0f * Ui->Scale / W, 0, 0, 0};
    Ui->Draw.Projection.Cols[1] = float4{0, -2.0f * Ui->Scale / H, 0, 0};
    Ui->Draw.Projection.Cols[2] = float4{0, 0, 1, 0};
    Ui->Draw.Projection.Cols[3] = float4{2.0f * Origin.x / W - 1.0f, 1.0f - 2.0f * Origin.y / H, 0, 1};
    Ui->Draw.TextureIndex = Ui->AtlasIndex;
    Ui->Draw.SamplerIndex = Ui->SamplerIndex;

    return true;
}

static void
UiEndFrame(ui_context* Ui)
{
    UiPushChunk(Ui);
    UiDrawTooltip(Ui);
    UiPopChunk(Ui, 3, 0x7FFFFFFF);
    UiPromoteChunks(Ui);

    for (uint32_t i = 0; i < UiMouse_Count; ++i) {
        Ui->MousePressed[i] = false;
        Ui->MouseReleased[i] = false;
    }

    for (uint32_t i = 0; i < KEY_COUNT; ++i)
        Ui->KeyPressed[i] = false;

    Ui->KeyQueueCount = 0;
    Ui->Wheel = 0;
    Ui->NavAccept = false;
    Ui->NavCancel = false;
    Ui->FrameActive = false;
    Ui->FrameCount++;
}

static void
UiEvent(ui_context* Ui, window_event* Event)
{
    float Scale = Ui->Scale > 0.0f ? Ui->Scale : 1.0f;

    switch (Event->Type) {
    case WindowEvent_MouseMove:
    case WindowEvent_MouseDown:
    case WindowEvent_MouseUp:
    case WindowEvent_MouseWheel: {
        Ui->Mouse =
            float2{((float)Event->Mouse.x - Ui->Origin.x) / Scale, ((float)Event->Mouse.y - Ui->Origin.y) / Scale};

        if (Event->Type == WindowEvent_MouseWheel) {
            Ui->Wheel += Event->Mouse.Wheel;
            break;
        }

        if (Event->Type == WindowEvent_MouseMove)
            break;

        int Button = (int)Event->Mouse.Button - (int)MouseButton_Left;
        if (Button < 0 || Button >= UiMouse_Count)
            break;

        if (Event->Type == WindowEvent_MouseDown) {
            Ui->MouseDown[Button] = true;
            Ui->MousePressed[Button] = true;
        } else {
            Ui->MouseDown[Button] = false;
            Ui->MouseReleased[Button] = true;
        }
    } break;

    case WindowEvent_KeyDown: {
        if ((uint32_t)Event->Key < KEY_COUNT) {
            if (!Ui->Keys[Event->Key]) {
                Ui->KeyPressed[Event->Key] = true;

                if (Ui->KeyQueueCount < COUNT(Ui->KeyQueue))
                    Ui->KeyQueue[Ui->KeyQueueCount++] = Event->Key;
            }

            Ui->Keys[Event->Key] = true;
        }
    } break;

    case WindowEvent_KeyUp: {
        if ((uint32_t)Event->Key < KEY_COUNT)
            Ui->Keys[Event->Key] = false;
    } break;

    default: {
    } break;
    }
}
