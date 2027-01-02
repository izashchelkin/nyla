static uint32_t
Win32KeyEncode(frontend* App, key Key, char* Buffer, uint32_t Capacity)
{
    win32_key* Entry = nullptr;
    for (uint32_t i = 0; i < COUNT(Win32Keys); ++i) {
        if (Win32Keys[i].Key == Key)
            Entry = &Win32Keys[i];
    }

    if (!Entry)
        return 0;

    bool* Keys = App->Input.Keys;
    bool Ctrl = Keys[Key_LeftCtrl] || Keys[Key_RightCtrl];
    uint32_t State = Entry->State | ((Keys[Key_LeftShift] || Keys[Key_RightShift]) ? WIN32_SHIFT : 0u) |
                     (Keys[Key_LeftCtrl] ? WIN32_LEFT_CTRL : 0u) | (Keys[Key_RightCtrl] ? WIN32_RIGHT_CTRL : 0u) |
                     (Keys[Key_LeftAlt] ? WIN32_LEFT_ALT : 0u) | (Keys[Key_RightAlt] ? WIN32_RIGHT_ALT : 0u);

    uint32_t Char = Entry->Char;
    if (Ctrl && Key == Key_Enter)
        Char = 10;
    else if (Ctrl && Key == Key_Backspace)
        Char = 127;

    return (uint32_t)snprintf(Buffer, Capacity, "\x1b[%u;%u;%u;1;%u;1_\x1b[%u;%u;%u;0;%u;1_", Entry->Vk, Entry->Scan, Char, State,
                              Entry->Vk, Entry->Scan, Char, State);
}

static bool
PointEqual(cell_point A, cell_point B)
{
    return A.Row == B.Row && A.Col == B.Col;
}

static bool
CopySelection(frontend* App, uint8_t* Out, uint32_t* Size)
{
    viewport* S = &App->Screen;
    if (!(S->Flags & VIEW_SELECTED))
        return false;

    if (!AcceptInput(App))
        return false;

    if (!S->Generation)
        return false;

    cell_point From = SelectionFirst(S);
    cell_point To = SelectionLast(S);
    uint64_t Top = ViewTop(S);
    if (From.Row < Top || To.Row - Top >= S->CellRows + S->ExtraRow)
        return false;

    uint64_t First = (From.Row - Top) * S->CellCols + From.Col;
    uint64_t Last = (To.Row - Top) * S->CellCols + To.Col;

    for (uint32_t Pass = 0; Pass < 2; ++Pass) {
        text_writer Writer{Pass ? Out : nullptr, MAX_COPY_SIZE, 0, 0, 0};

        for (uint64_t At = First; At <= Last; ++At) {
            uint32_t Row = (uint32_t)(At / S->CellCols);
            uint32_t Col = (uint32_t)(At % S->CellCols);
            decoded_cell* Cell = S->Cells + At;
            bool Newline = Col + 1 == S->CellCols && At < Last && !S->Wrapped[Row];
            if (!TextCell(&Writer, Cell->Codepoint, Cell->Attrs, Newline))
                return false;
        }

        if (Pass)
            *Size = Writer.Trimmed;
    }

    return true;
}

static void
RequestSelection(frontend* App, bool Primary)
{
    frontend_clipboard* Clipboard = &App->Clipboard;
    viewport* Screen = &App->Screen;
    if (!(Screen->Flags & VIEW_SELECTED))
        return;

    if (!AcceptInput(App))
        return;

    Clipboard->Range = SelectionCopyRange(Screen);

    Clipboard->SessionId = App->SessionState.SessionId;
    Clipboard->Flags |= CLIPBOARD_WANTED;
    SET_FLAG(Clipboard->Flags, CLIPBOARD_PRIMARY_WANTED, Primary);
}
