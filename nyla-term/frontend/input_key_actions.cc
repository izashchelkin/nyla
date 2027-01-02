static void
FinishSelection(frontend* App)
{
    if (!(App->Screen.Flags & VIEW_SELECTING) || (App->Input.Flags & INPUT_MOUSE_LEFT) ||
        App->Input.Keys[Key_LeftShift] || App->Input.Keys[Key_RightShift])
        return;

    App->Screen.Flags &= ~(VIEW_SELECTING);
    App->Input.SelectionScrollAt = 0;
    OwnPrimary(App);
}

static bool
Send(frontend* App, byteview Bytes, bool Follow)
{
    frontend_search* Search = &App->Search;
    if (Search->Flags & SEARCH_OPEN) {
        if (!(Search->Flags & SEARCH_EDITING) || Bytes.Size > SEARCH_CAPACITY - Search->Size)
            return false;

        for (uint64_t i = 0; i < Bytes.Size; ++i) {
            if (Bytes.Data[i] < 32 || Bytes.Data[i] == 127)
                return false;
        }

        SearchReplace(App, Search->Cursor, Search->Cursor, Bytes);

        return true;
    }

    viewport* Screen = &App->Screen;
    backend_picker* BackendPicker = &App->BackendPicker;
    if (((BackendPicker->Flags & BACKEND_PICKER_OPEN) != 0) && ((BackendPicker->Flags & BACKEND_PICKER_CREATING) != 0)) {
        uint32_t Size = (uint32_t)strlen(BackendPicker->Name);
        if (Bytes.Size > PROFILE_NAME_CAPACITY - 1 - Size)
            return false;

        for (uint64_t i = 0; i < Bytes.Size; ++i) {
            char Name[2]{(char)Bytes.Data[i], 0};

            if (!ProfileNameValid(Name))
                return false;
        }

        memcpy(BackendPicker->Name + Size, Bytes.Data, Bytes.Size);
        BackendPicker->Name[Size + Bytes.Size] = 0;
        BackendPicker->Error[0] = 0;
        App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;

        return true;
    }

    if (!App->SessionState.SessionId)
        return false;

    if (App->SessionState.Flags & SESSION_SIZE_MISMATCH)
        return false;

    if (PickerOpen(App))
        return false;

    input* Input = &App->Input;
    if (Bytes.Size > INPUT_QUEUE_CAPACITY - (Input->End - Input->Begin))
        return false;

    if (Bytes.Size > INPUT_QUEUE_CAPACITY - Input->End) {
        memmove(Input->Pending, Input->Pending + Input->Begin, Input->End - Input->Begin);
        Input->End -= Input->Begin;
        Input->Begin = 0;
    }

    input_segment* Segment = Input->SegmentEnd != Input->SegmentBegin
                                      ? Input->Segments + (Input->SegmentEnd - 1) % INPUT_SEGMENT_CAPACITY
                                      : nullptr;
    if (!Segment || Segment->SessionId != App->SessionState.SessionId || Segment->Cols != Screen->Cols || Segment->Rows != Screen->Rows) {
        if (Input->SegmentEnd - Input->SegmentBegin == INPUT_SEGMENT_CAPACITY)
            return false;

        Segment = Input->Segments + Input->SegmentEnd++ % INPUT_SEGMENT_CAPACITY;
        *Segment = input_segment{App->SessionState.SessionId, Screen->Cols, Screen->Rows, 0};
    }

    Segment->Size += (uint32_t)Bytes.Size;
    memcpy(Input->Pending + Input->End, Bytes.Data, Bytes.Size);
    Input->End += (uint32_t)Bytes.Size;

    if (Follow) {
        if (Screen->Scroll)
            App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;

        SetScrollRows(Screen, 0);

        if (Bytes.Size)
            App->Renderer.CursorBlinkStart = GetMonoTimeMicros();
    }

    return true;
}

static void
Key(frontend* App, key Key, bool Down)
{
    App->Input.Keys[Key] = Down;

    if (Key == Key_LeftShift || Key == Key_RightShift)
        FinishSelection(App);

    if (!Down)
        return;

    viewport* Screen = &App->Screen;
    if (Key == Key_Escape && ((Screen->Flags & VIEW_SELECTED) != 0)) {
        bool Visible = !PointEqual(Screen->SelectionStart, Screen->SelectionEnd);
        Screen->Flags &= ~(VIEW_SELECTING | VIEW_SELECTED);
        App->Input.SelectionScrollAt = 0;
        App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;

        if (Visible)
            return;
    }

    bool Shift = App->Input.Keys[Key_LeftShift] || App->Input.Keys[Key_RightShift];
    bool Ctrl = App->Input.Keys[Key_LeftCtrl] || App->Input.Keys[Key_RightCtrl];
    bool Alt = App->Input.Keys[Key_LeftAlt] || App->Input.Keys[Key_RightAlt];

    uint32_t Modifier = 1 + Shift + Ctrl * 4 + Alt * 2;
    char Buffer[64];
    uint32_t Count = 0;

    if (Shift && Key == Key_PageUp) {
        SetScrollRows(&App->Screen, ((App->Screen.Flags & VIEW_IN_ALT_SCREEN) != 0) ? 0 : MinU32(App->Screen.HistoryRows, App->Screen.Scroll + App->Screen.Rows));
        return;
    }

    if (Shift && Key == Key_PageDown) {
        SetScrollRows(&App->Screen, App->Screen.Scroll > App->Screen.Rows ? App->Screen.Scroll - App->Screen.Rows : 0);
        return;
    }

    if (App->Screen.Flags & VIEW_WIN32_INPUT) {
        Count = Win32KeyEncode(App, Key, Buffer, sizeof(Buffer));
        if (Count)
            Send(App, byteview{(uint8_t*)Buffer, Count}, true);

        return;
    }

    char Final = 0;

    switch (Key) {
    case Key_ArrowUp: {
        Final = 'A';
    } break;

    case Key_ArrowDown: {
        Final = 'B';
    } break;

    case Key_ArrowRight: {
        Final = 'C';
    } break;

    case Key_ArrowLeft: {
        Final = 'D';
    } break;

    case Key_Home: {
        Final = 'H';
    } break;

    case Key_End: {
        Final = 'F';
    } break;

    default: {
    } break;
    }

    if (Final) {
        if (Modifier > 1)
            Count = (uint32_t)snprintf(Buffer, sizeof(Buffer), "\x1b[1;%u%c", Modifier, Final);
        else
            Count = (uint32_t)snprintf(Buffer, sizeof(Buffer), "\x1b%c%c",
                                       ((App->Screen.Flags & VIEW_APPLICATION_CURSOR_KEYS) != 0) ? 'O' : '[', Final);
    } else {
        uint32_t Number = 0;

        switch (Key) {
        case Key_Insert: {
            Number = 2;
        } break;

        case Key_Delete: {
            Number = 3;
        } break;

        case Key_PageUp: {
            Number = 5;
        } break;

        case Key_PageDown: {
            Number = 6;
        } break;

        case Key_F5: {
            Number = 15;
        } break;

        case Key_F6: {
            Number = 17;
        } break;

        case Key_F7: {
            Number = 18;
        } break;

        case Key_F8: {
            Number = 19;
        } break;

        case Key_F9: {
            Number = 20;
        } break;

        case Key_F10: {
            Number = 21;
        } break;

        case Key_F11: {
            Number = 23;
        } break;

        case Key_F12: {
            Number = 24;
        } break;

        default: {
        } break;
        }

        if (Number) {
            if (Modifier > 1)
                Count = (uint32_t)snprintf(Buffer, sizeof(Buffer), "\x1b[%u;%u~", Number, Modifier);
            else
                Count = (uint32_t)snprintf(Buffer, sizeof(Buffer), "\x1b[%u~", Number);
        } else if (Key >= Key_F1 && Key <= Key_F4) {
            if (Modifier > 1) {
                Count = (uint32_t)snprintf(Buffer, sizeof(Buffer), "\x1b[1;%u%c", Modifier, 'P' + Key - Key_F1);
            } else {
                Buffer[0] = 27;
                Buffer[1] = 'O';
                Buffer[2] = (char)('P' + Key - Key_F1);
                Count = 3;
            }
        } else if (Key == Key_Tab && Shift) {
            memcpy(Buffer, "\x1b[Z", 3);
            Count = 3;
        } else if (Key == Key_Enter && Shift) {
            Count = (uint32_t)snprintf(Buffer, sizeof(Buffer), "\x1b[13;%uu", Modifier);
        } else if (Key == Key_Enter || Key == Key_Tab || Key == Key_Backspace || Key == Key_Escape) {
            if (Alt)
                Buffer[Count++] = 27;

            Buffer[Count++] = Key == Key_Enter ? '\r' : Key == Key_Tab ? '\t' : Key == Key_Backspace ? 127 : 27;
        }
    }

    if (Count)
        Send(App, byteview{(uint8_t*)Buffer, Count}, true);
}

static void
SetScrollPosition(frontend* App, double Position)
{
    viewport* Screen = &App->Screen;
    if (!AcceptInput(App) || (Screen->Flags & VIEW_IN_ALT_SCREEN))
        return;

    Position = ClampF64(Position, 0.0, (double)Screen->HistoryRows);
    uint32_t Rows = (uint32_t)ceil(Position);
    if (Rows != Screen->Scroll)
        App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;

    Screen->Scroll = Rows;
    Screen->ScrollSubcell = (float)(Position - Rows);
    if (App->Search.Padding)
        App->Renderer.Flags |= RENDERER_DIRTY;

    App->Search.Padding = 0;
    App->Search.Recenter = 0;
    App->Renderer.Flags |= RENDERER_REDRAW | RENDERER_URGENT;
}

static void
ScrollPixels(frontend* App, double Pixels)
{
    viewport* Screen = &App->Screen;
    SetScrollPosition(App, Screen->Scroll + (double)Screen->ScrollSubcell + Pixels / App->Renderer.Font->CellHeight);
}

static bool
ScrollbarMouse(frontend* App, window_event* E, uint32_t ScrollLines)
{
    viewport* Screen = &App->Screen;
    frontend_renderer* Renderer = &App->Renderer;

    if (!AcceptInput(App)) {
        Screen->Flags &= ~(VIEW_SCROLLBAR_PRESSED | VIEW_SCROLLBAR_DRAGGING);

        return false;
    }

    if (Screen->Flags & VIEW_IN_ALT_SCREEN) {
        Screen->Flags &= ~(VIEW_SCROLLBAR_PRESSED | VIEW_SCROLLBAR_DRAGGING);

        return false;
    }

    scrollbar Bar = Scrollbar(App);
    bool Inside = E->Mouse.x >= Bar.Left && E->Mouse.x < Bar.Left + Bar.Width &&
                  E->Mouse.y >= Bar.Top && E->Mouse.y < Bar.Top + Bar.Height;

    if (((App->Search.Flags & SEARCH_OPEN) != 0) && ((((Screen->Flags & VIEW_SCROLLBAR_PRESSED) != 0) && E->Type == WindowEvent_MouseMove) ||
        (Inside && (E->Type == WindowEvent_MouseDown || E->Type == WindowEvent_MouseWheel)))) {
        if (App->Search.Padding)
            Renderer->Flags |= RENDERER_DIRTY;

        App->Search.Padding = 0;
        App->Search.Recenter = 0;
    }

    if (Screen->Flags & VIEW_SCROLLBAR_PRESSED) {
        if (((Screen->Flags & VIEW_SCROLLBAR_DRAGGING) != 0) && E->Type == WindowEvent_MouseMove) {
            int32_t Travel = Bar.Height - Bar.ThumbHeight;
            int32_t Position = MaxI32(0, MinI32(E->Mouse.y - Screen->ScrollbarGrab - Bar.Top, Travel));
            double Target = Travel ? (double)Screen->HistoryRows * (Travel - Position) / Travel : 0;
            SetScrollPosition(App, Target);
        }

        if (E->Type == WindowEvent_MouseUp && E->Mouse.Button == MouseButton_Left) {
            Screen->Flags &= ~(VIEW_SCROLLBAR_PRESSED | VIEW_SCROLLBAR_DRAGGING);
            Renderer->Flags |= RENDERER_DIRTY | RENDERER_URGENT;
        }

        return true;
    }

    if (!Inside)
        return false;

    if (Screen->Flags & VIEW_SELECTING)
        return false;

    if ((App->Input.Flags & INPUT_MOUSE_MASK))
        return false;

    if (E->Type == WindowEvent_MouseDown && E->Mouse.Button == MouseButton_Left) {
        Screen->Flags |= VIEW_SCROLLBAR_PRESSED;

        if (E->Mouse.y < Bar.ThumbTop) {
            SetScrollRows(Screen, MinU32(Screen->HistoryRows, Screen->Scroll + Screen->Rows));
        } else if (E->Mouse.y >= Bar.ThumbTop + Bar.ThumbHeight) {
            SetScrollRows(Screen, Screen->Scroll > Screen->Rows ? Screen->Scroll - Screen->Rows : 0);
        } else if (Screen->HistoryRows && Bar.Height > Bar.ThumbHeight) {
            Screen->Flags |= VIEW_SCROLLBAR_DRAGGING;
            Screen->ScrollbarGrab = E->Mouse.y - Bar.ThumbTop;
        }

        App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;
        Renderer->Flags |= RENDERER_DIRTY | RENDERER_URGENT;
    }

    if (E->Type == WindowEvent_MouseWheel) {
        int64_t Scroll = (int64_t)Screen->Scroll + (int64_t)E->Mouse.Wheel * ScrollLines;
        SetScrollRows(Screen, (uint32_t)ClampI64(Scroll, (int64_t)0, (int64_t)Screen->HistoryRows));
        App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;
        Renderer->Flags |= RENDERER_DIRTY | RENDERER_URGENT;
    }

    return true;
}

static bool
Copy(frontend* App)
{
    return CopySelection(App, App->Clipboard.Data, &App->Clipboard.Size);
}

static void
ScrollPaste(frontend* App, int64_t Row)
{
    LayoutPaste(App);
    frontend_clipboard* Clipboard = &App->Clipboard;
    uint32_t Visible = MaxU32(1u, (uint32_t)App->Screen.Rows - 1);
    Clipboard->PasteScroll = (uint32_t)ClampI64(Row, (int64_t)0, (int64_t)(Clipboard->PasteRows - MinU32(Clipboard->PasteRows, Visible)));
    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
}

static bool
HandleMouse(frontend* App, window_event* E, uint32_t ScrollLines)
{
    frontend_renderer* Renderer = &App->Renderer;
    viewport* S = &App->Screen;

    if (App->Clipboard.Flags & CLIPBOARD_PASTE_CONFIRM) {
        if (E->Type == WindowEvent_MouseWheel)
            ScrollPaste(App, (int64_t)App->Clipboard.PasteScroll - (int64_t)E->Mouse.Wheel * ScrollLines);

        return true;
    }

    if (ScrollbarMouse(App, E, ScrollLines))
        return true;

    if (!AcceptInput(App))
        return true;

    App->Input.SelectionX = E->Mouse.x;
    App->Input.SelectionY = E->Mouse.y;
    if (E->Type == WindowEvent_MouseMove && (S->Flags & VIEW_SELECTING) && !App->Input.SelectionScrollAt)
        App->Input.SelectionScrollAt = GetMonoTimeMicros() + SELECTION_SCROLL_US;

    if (((App->Search.Flags & SEARCH_OPEN) != 0) && E->Type == WindowEvent_MouseWheel && E->Mouse.Wheel) {
        App->Search.Padding = 0;
        App->Search.Recenter = 0;
    }

    if (E->Type == WindowEvent_MouseWheel && !E->Mouse.Wheel)
        return true;

    bool Shift = App->Input.Keys[Key_LeftShift] || App->Input.Keys[Key_RightShift];
    bool Ctrl = App->Input.Keys[Key_LeftCtrl] || App->Input.Keys[Key_RightCtrl];
    bool Alt = App->Input.Keys[Key_LeftAlt] || App->Input.Keys[Key_RightAlt];
    uint32_t Button = E->Mouse.Button == MouseButton_Left ? 0 : E->Mouse.Button == MouseButton_Middle ? 1 : 2;
    bool Outside = E->Mouse.y < (int32_t)ContentTop(App) ||
                   (E->Type != WindowEvent_MouseWheel &&
                    (E->Mouse.x < (int32_t)ContentLeft(App) ||
                     E->Mouse.x >= (int32_t)(ContentLeft(App) + S->Cols * Renderer->Font->CellWidth) ||
                     E->Mouse.y >= (int32_t)(ContentTop(App) + S->Rows * Renderer->Font->CellHeight)));

    bool SelectionReleased = E->Type == WindowEvent_MouseUp && E->Mouse.Button == MouseButton_Left && ((S->Flags & VIEW_SELECTING) != 0);
    uint32_t Before = (App->Input.Flags & INPUT_MOUSE_MASK);

    if (E->Type == WindowEvent_MouseDown && !Outside)
        App->Input.Flags |= 1u << Button;

    if (E->Type == WindowEvent_MouseUp) {
        App->Input.Flags &= ~(1u << Button);

        if (Outside && E->Mouse.Button == MouseButton_Left && ((S->Flags & VIEW_SELECTING) != 0)) {
            ExtendSelection(App, SelectionPoint(App, E->Mouse.x, E->Mouse.y));
            App->Input.ClickAt = 0;
            FinishSelection(App);
        }
    }

    if (Outside && E->Type == WindowEvent_MouseMove && ((S->Flags & VIEW_SELECTING) != 0))
        ExtendSelection(App, SelectionPoint(App, E->Mouse.x, E->Mouse.y));

    if (Outside && !(E->Type == WindowEvent_MouseUp && (Before & (1u << Button)) && !Shift &&
                     S->MouseMode != MouseMode_None))
        return !SelectionReleased;

    uint32_t Buttons = (App->Input.Flags & INPUT_MOUSE_MASK);

    if (!Shift && !S->Scroll && S->MouseMode != MouseMode_None) {
        bool Motion = E->Type == WindowEvent_MouseMove;
        if (Motion && S->MouseMode != MouseMode_AnyEvent &&
            !(Buttons && S->MouseMode == MouseMode_ButtonEvent))
            return true;

        if (Motion)
            Button = Buttons & 1 ? 0 : Buttons & 2 ? 1 : Buttons & 4 ? 2 : 3;

        bool Release = E->Type == WindowEvent_MouseUp;

        if (E->Type == WindowEvent_MouseWheel)
            Button = E->Mouse.Wheel > 0 ? 64 : 65;

        uint32_t Code = Button + (Shift ? 4 : 0) + (Alt ? 8 : 0) + (Ctrl ? 16 : 0) + (Motion ? 32 : 0);
        uint32_t Col =
            (uint32_t)MaxI32(1, MinI32((E->Mouse.x - (int32_t)ContentLeft(App)) / (int32_t)Renderer->Font->CellWidth + 1, (int32_t)S->Cols));

        uint32_t Row =
            (uint32_t)MaxI32(1, MinI32((E->Mouse.y - (int32_t)ContentTop(App)) / (int32_t)Renderer->Font->CellHeight + 1,
                                       (int32_t)S->Rows));

        uint8_t Buffer[64];
        uint32_t Count;

        if (S->MouseFormat == MouseFormat_Sgr) {
            Count = (uint32_t)snprintf((char*)Buffer, sizeof(Buffer), "\x1b[<%u;%u;%u%c", Code, Col, Row,
                                       Release ? 'm' : 'M');
        } else if (S->MouseFormat == MouseFormat_Urxvt) {
            Count = (uint32_t)snprintf((char*)Buffer, sizeof(Buffer), "\x1b[%u;%u;%uM",
                                       (Release ? ((Code & ~3u) | 3u) : Code) + 32, Col, Row);
        } else {
            memcpy(Buffer, "\x1b[M", 3);
            Count = 3;
            Code = (Release ? ((Code & ~3u) | 3u) : Code) + 32;

            if (S->MouseFormat == MouseFormat_Utf8) {
                Count += Utf8(Code, Buffer + Count);
                Count += Utf8(Col + 32, Buffer + Count);
                Count += Utf8(Row + 32, Buffer + Count);
            } else {
                if (Col > 223 || Row > 223)
                    return true;

                Buffer[Count++] = (uint8_t)Code;
                Buffer[Count++] = (uint8_t)(Col + 32);
                Buffer[Count++] = (uint8_t)(Row + 32);
            }
        }

        uint64_t Repeats = E->Type == WindowEvent_MouseWheel ? (uint64_t)llabs((int64_t)E->Mouse.Wheel) : 1;

        for (uint64_t i = 0; i < Repeats; ++i) {
            if (!Send(App, byteview{Buffer, Count}, false))
                break;
        }

        return true;
    }

    if (E->Type == WindowEvent_MouseWheel) {
        int64_t Scroll = (int64_t)S->Scroll + (int64_t)E->Mouse.Wheel * ScrollLines;
        SetScrollRows(S, ((S->Flags & VIEW_IN_ALT_SCREEN) != 0) ? 0 : (uint32_t)ClampI64(Scroll, (int64_t)0, (int64_t)S->HistoryRows));
    }

    if (E->Type == WindowEvent_MouseDown && E->Mouse.Button == MouseButton_Left) {
        Renderer->CopyStart = 0;
        cell_point Point = SelectionPoint(App, E->Mouse.x, E->Mouse.y);
        uint64_t Now = GetMonoTimeMicros();
        input* Input = &App->Input;
        bool Repeated = (S->Flags & VIEW_SELECTED) && Input->ClickAt && Now - Input->ClickAt < 400000 && PointEqual(Input->ClickPoint, Point);
        Input->SelectionClicks = Repeated ? Input->SelectionClicks % 3 + 1 : 1;
        Input->ClickAt = Now;
        Input->ClickPoint = Point;
        Input->SelectionScrollAt = 0;
        Input->Flags &= ~INPUT_SELECTION_SCROLLED;
        S->Flags |= VIEW_SELECTED | VIEW_SELECTING;
        SelectionRange(App, Point, &S->SelectionAnchor, &S->SelectionAnchorEnd);
        ExtendSelection(App, Point);
    }

    if (E->Type == WindowEvent_MouseMove && ((S->Flags & VIEW_SELECTING) != 0))
        ExtendSelection(App, SelectionPoint(App, E->Mouse.x, E->Mouse.y));

    if (E->Type == WindowEvent_MouseUp && E->Mouse.Button == MouseButton_Left && ((S->Flags & VIEW_SELECTING) != 0)) {
        cell_point Point = SelectionPoint(App, E->Mouse.x, E->Mouse.y);
        ExtendSelection(App, Point);

        if (!PointEqual(Point, App->Input.ClickPoint))
            App->Input.ClickAt = 0;

        FinishSelection(App);
    }

    return false;
}

static void
SendPaste(frontend* App, byteview Bytes)
{
    viewport* Screen = &App->Screen;
    uint32_t Prefix = ((Screen->Flags & VIEW_BRACKETED_PASTE) != 0) ? 6 : 0;
    if (!Bytes.Size || !AcceptInput(App) || Bytes.Size + Prefix * 2 > INPUT_QUEUE_CAPACITY - (App->Input.End - App->Input.Begin))
        return;

    uint8_t* Mark = App->Scratch.At;
    uint8_t* Text = PUSH_ALLOC_UNINITIALIZED(&App->Scratch, uint8_t, Bytes.Size + Prefix * 2);
    uint64_t Size = Prefix;

    if (Prefix)
        memcpy(Text, "\x1b[200~", Prefix);

    for (uint64_t i = 0; i < Bytes.Size; ++i) {
        uint8_t Byte = Bytes.Data[i];
        if ((Prefix && Byte == 0x1b) || (Byte == '\n' && i && Bytes.Data[i - 1] == '\r'))
            continue;

        Text[Size++] = Byte == '\n' ? '\r' : Byte;
    }

    if (Prefix) {
        memcpy(Text + Size, "\x1b[201~", Prefix);
        Size += Prefix;
    }

    Send(App, byteview{Text, Size}, true);

    App->Scratch.At = Mark;
}

static bool
PasteConfirmKey(frontend* App, key Key, bool Ctrl)
{
    frontend_clipboard* Clipboard = &App->Clipboard;
    if (!Ctrl && Key == Key_Y) {
        Clipboard->Flags &= ~(CLIPBOARD_PASTE_CONFIRM);

        if (Clipboard->PasteSessionId == App->SessionState.SessionId && Clipboard->PasteBackend == App->BackendPicker.Current)
            SendPaste(App, byteview{Clipboard->PasteBytes, Clipboard->PasteSize});
    } else if (Key == Key_N || Key == Key_Escape || (Ctrl && Key == Key_G)) {
        Clipboard->Flags &= ~(CLIPBOARD_PASTE_CONFIRM);
    } else if (!Ctrl) {
        int64_t Row = Clipboard->PasteScroll;
        uint32_t Page = MaxU32(1u, (uint32_t)App->Screen.Rows - 1);
        if (Key == Key_ArrowUp) {
            --Row;
        } else if (Key == Key_ArrowDown) {
            ++Row;
        } else if (Key == Key_PageUp) {
            Row -= Page;
        } else if (Key == Key_PageDown || Key == Key_Space) {
            Row += Page;
        } else if (Key == Key_Home) {
            Row = 0;
        } else if (Key == Key_End) {
            Row = INT64_MAX;
        }

        ScrollPaste(App, Row);
    }

    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;

    return true;
}

static bool
MetaKey(frontend* App, key Key, bool Down)
{
    if (!Down)
        return false;

    App->Screen.Flags &= ~(VIEW_SCROLLBAR_PRESSED | VIEW_SCROLLBAR_DRAGGING);

    session_picker* SessionPicker = &App->SessionPicker;
    session_state* W = &App->SessionState;
    bool Ctrl = App->Input.Keys[Key_LeftCtrl] || App->Input.Keys[Key_RightCtrl];
    bool Alt = App->Input.Keys[Key_LeftAlt] || App->Input.Keys[Key_RightAlt];
    if (App->Clipboard.Flags & CLIPBOARD_PASTE_CONFIRM)
        return PasteConfirmKey(App, Key, Ctrl);

    if (Ctrl && !Alt && (Key == Key_Equal || Key == Key_Minus || Key == Key_0)) {
        if (Key == Key_0) {
            SetFontScale(App, 100);
            return true;
        }

        int32_t Step = Key == Key_Equal ? 1 : -1;
        for (int32_t Index = (int32_t)FontZoom(&App->Renderer) + Step; Index >= 0 && Index < FONT_ZOOM_COUNT; Index += Step) {
            if (SetFontScale(App, ZoomValues[Index]))
                break;
        }

        return true;
    }

    if (App->Search.Flags & SEARCH_OPEN) {
        if (Ctrl && Key == Key_Tab) {
            CloseSearch(App);
        } else {
            return SearchKey(App, Key, Ctrl);
        }
    }

    if (((SessionPicker->Flags & SESSION_PICKER_OPEN) != 0) && !(SessionPicker->Flags & SESSION_PICKER_KILL_PENDING) && Ctrl && Key == Key_S && ((W->Flags & SESSION_READY) != 0)) {
        OpenSearch(App);
        return true;
    }

    if (App->SettingsPicker.Flags & SETTINGS_PICKER_OPEN)
        return SettingsPickerKey(App, Key, Ctrl);

    if (App->BackendPicker.Flags & BACKEND_PICKER_OPEN)
        return BackendPickerKey(App, Key, Ctrl);

    if (((SessionPicker->Flags & SESSION_PICKER_OPEN) != 0) && !(SessionPicker->Flags & SESSION_PICKER_KILL_PENDING) && Ctrl && Key == Key_Q) {
        ScanFonts(&App->Renderer, &App->Scratch);
        OpenSettingsPicker(App, SETTINGS_PAGE_FONT);
        return true;
    }

    if (((SessionPicker->Flags & SESSION_PICKER_OPEN) != 0) && !(SessionPicker->Flags & SESSION_PICKER_KILL_PENDING) && Ctrl && Key == Key_O) {
        OpenBackendPicker(App);
        return true;
    }

    if (SessionPicker->Flags & SESSION_PICKER_KILL_PENDING)
        return SessionPickerKey(App, Key, Ctrl);

    if (Ctrl && Key == Key_Tab) {
        if (W->SessionCount) {
            bool Previous = App->Input.Keys[Key_LeftShift] || App->Input.Keys[Key_RightShift];
            SelectSession(App, Previous ? (SessionPicker->Choice + W->SessionCount - 1) % W->SessionCount : (SessionPicker->Choice + 1) % W->SessionCount);
            SessionPicker->Flags &= ~(SESSION_PICKER_OPEN);
            RequestViewResize(App);
        }

        return true;
    }

    if (Ctrl && Key == Key_X) {
        if (((SessionPicker->Flags & SESSION_PICKER_OPEN) != 0) && ((W->Flags & SESSION_READY) != 0)) {
            SessionPicker->Flags &= ~(SESSION_PICKER_OPEN);

            uint8_t Byte = 24;
            Send(App, byteview{&Byte, 1}, true);
        } else {
            SessionPicker->Flags |= SESSION_PICKER_OPEN;
            W->Flags &= ~(SESSION_RESIZE_WANTED);
            App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;

            if (!ConnectionConnected(&App->Connection))
                W->ConnectUntil = GetMonoTimeMicros() + 5000000;
        }

        App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;

        return true;
    }

    if (!(SessionPicker->Flags & SESSION_PICKER_OPEN)) {
        if (W->Flags & SESSION_SIZE_MISMATCH) {
            if (Key == Key_Enter && !Ctrl && !App->Input.Keys[Key_LeftAlt] && !App->Input.Keys[Key_RightAlt]) {
                RequestViewResize(App);
            }

            return true;
        }

        return false;
    }

    return SessionPickerKey(App, Key, Ctrl);
}

static void
OwnClipboard(frontend* App)
{
    if (Copy(App)) {
        if (PublishCopy(App, App->Clipboard.Data, App->Clipboard.Size))
            ConfirmCopy(App, App->Clipboard.Size);
    } else {
        RequestSelection(App, false);
    }
}

static void
PasteBytes(frontend* App, byteview Bytes)
{
    frontend_clipboard* Clipboard = &App->Clipboard;
    if (!Bytes.Size || !AcceptInput(App))
        return;

    if ((App->Screen.Flags & VIEW_BRACKETED_PASTE) || (App->Search.Flags & SEARCH_OPEN)) {
        SendPaste(App, Bytes);
        return;
    }

    bool Control = false;
    uint32_t Lines = 0;

    for (uint64_t i = 0; i < Bytes.Size; ++i) {
        uint8_t Byte = Bytes.Data[i];
        Control |= (Byte < 32 && Byte != '\t') || Byte == 127;

        if (Byte == '\n' || (Byte == '\r' && (i + 1 == Bytes.Size || Bytes.Data[i + 1] != '\n')))
            ++Lines;
    }

    if (!Control) {
        SendPaste(App, Bytes);
        return;
    }

    if (Bytes.Size > INPUT_QUEUE_CAPACITY)
        return;

    memcpy(Clipboard->PasteBytes, Bytes.Data, Bytes.Size);
    Clipboard->PasteSize = (uint32_t)Bytes.Size;
    Clipboard->PasteLines = Lines + (Bytes.Data[Bytes.Size - 1] != '\n' && Bytes.Data[Bytes.Size - 1] != '\r');
    Clipboard->PasteCols = 0;
    Clipboard->PasteScroll = 0;
    Clipboard->PasteSessionId = App->SessionState.SessionId;
    Clipboard->PasteBackend = App->BackendPicker.Current;
    Clipboard->Flags |= CLIPBOARD_PASTE_CONFIRM;
    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
}

static void
PollPaste(frontend* App)
{
    frontend_clipboard* Clipboard = &App->Clipboard;
    if (!(Clipboard->Flags & CLIPBOARD_PASTE_PENDING))
        return;

    byteview Bytes{};
    window_clipboard_result Result = WinPollClipboard(&Bytes);
    if (Result == WindowClipboard_Pending)
        return;

    Clipboard->Flags &= ~(CLIPBOARD_PASTE_PENDING);
    if (Result != WindowClipboard_Ready)
        return;

    if (Clipboard->PasteSessionId != App->SessionState.SessionId || Clipboard->PasteBackend != App->BackendPicker.Current)
        return;

    PasteBytes(App, Bytes);
}

static void
Paste(frontend* App, window_clipboard Selection)
{
    frontend_clipboard* Clipboard = &App->Clipboard;
    if (!AcceptInput(App) || !WinRequestClipboard(Selection))
        return;

    Clipboard->Flags |= CLIPBOARD_PASTE_PENDING;
    Clipboard->PasteSessionId = App->SessionState.SessionId;
    Clipboard->PasteBackend = App->BackendPicker.Current;
    PollPaste(App);
}

static void
CancelPointer(frontend* App)
{
    App->Screen.Flags &= ~(VIEW_SELECTING | VIEW_SCROLLBAR_PRESSED | VIEW_SCROLLBAR_DRAGGING);
    App->Input.SelectionScrollAt = 0;
}

static void
InvalidateEvent(frontend* App, window_event* E)
{
    if (E->Type == WindowEvent_Repaint) {
        App->Renderer.Flags |= RENDERER_REDRAW | RENDERER_URGENT;
        return;
    }

    if (E->Type == WindowEvent_Native)
        return;

    if (E->Type == WindowEvent_Visibility) {
        if (E->Visible) {
            App->Renderer.Flags &= ~(RENDERER_HIDDEN);
            App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_REDRAW | RENDERER_URGENT;
        } else {
            App->Renderer.Flags |= RENDERER_HIDDEN;
        }

        return;
    }

    if (E->Type == WindowEvent_MouseMove && !(App->Screen.Flags & (VIEW_SELECTING | VIEW_SCROLLBAR_PRESSED)))
        return;

    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
}
