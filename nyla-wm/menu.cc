static pid_t
LaunchProgram(const char** Argv)
{
    uint64_t Begin = GetMonoTimeNanos();
    pid_t Pid = SpawnProcess(Argv, false);
    if (Pid > 0)
        MetricsEvent(&App->Metrics.Handle, App->Metrics.Launch, (int64_t)(GetMonoTimeNanos() - Begin));

    return Pid;
}

static void
MenuInit(menu* Menu, xkb_context* Xkb)
{
    Menu->Text = AllocAlloc(MENU_TEXT_CAPACITY);
    Menu->Items = PUSH_ALLOC_UNINITIALIZED(&PermanentAlloc, menu_item, MENU_MAX_ITEMS);
    Menu->Matches = PUSH_ALLOC_UNINITIALIZED(&PermanentAlloc, uint32_t, MENU_MAX_ITEMS);
    Menu->Probes = PUSH_ALLOC(&PermanentAlloc, menu_probe, MENU_PROBES);

    xkb_compose_table* Table = xkb_compose_table_new_from_locale(Xkb, "en_US.UTF-8", XKB_COMPOSE_COMPILE_NO_FLAGS);
    if (!Table)
        return;

    Menu->Compose = xkb_compose_state_new(Table, XKB_COMPOSE_STATE_NO_FLAGS);
    xkb_compose_table_unref(Table);
}

static char*
MenuSaveText(menu* Menu, const char* Text)
{
    size_t Size = strlen(Text) + 1;
    if (Size > (size_t)(Menu->Text.End - Menu->Text.At))
        return nullptr;

    char* Result = PUSH_ALLOC_UNINITIALIZED(&Menu->Text, char, Size);
    memcpy(Result, Text, Size);

    return Result;
}

static int
MenuCompareItems(const void* A, const void* B)
{
    int Result = strcmp(((menu_item*)A)->Name, ((menu_item*)B)->Name);
    if (Result)
        return Result;

    return (int32_t)((menu_item*)A)->Order - (int32_t)((menu_item*)B)->Order;
}

static uint8_t
AsciiLower(uint8_t Byte)
{
    return Byte >= 'A' && Byte <= 'Z' ? Byte + ('a' - 'A') : Byte;
}

static int32_t
MenuMatchRank(char* Name, char* Query)
{
    if (!*Query)
        return 2;

    for (uint32_t Start = 0; Name[Start]; ++Start) {
        uint32_t At = 0;
        while (Query[At] && Name[Start + At] && AsciiLower(Name[Start + At]) == AsciiLower(Query[At]))
            ++At;

        if (!Query[At])
            return Start ? 2 : (Name[At] ? 1 : 0);
    }

    return -1;
}

static void
MenuFilter(menu* Menu)
{
    Menu->MatchCount = 0;
    for (int32_t Rank = 0; Rank < 3; ++Rank) {
        for (uint32_t i = 0; i < Menu->Count; ++i) {
            if (MenuMatchRank(Menu->Items[i].Name, Menu->Query) == Rank)
                Menu->Matches[Menu->MatchCount++] = i;
        }
    }
    Menu->Selected = 0;
    Menu->Scroll = 0;
}

static uint32_t
PreviousChar(char* Text, uint32_t At)
{
    if (At)
        --At;

    while (At && ((uint8_t)Text[At] & 0xc0) == 0x80)
        --At;

    return At;
}

static uint32_t
NextChar(char* Text, uint32_t At)
{
    if (Text[At])
        ++At;

    while (((uint8_t)Text[At] & 0xc0) == 0x80)
        ++At;

    return At;
}

static void
MenuInsertText(menu* Menu, char* Text)
{
    size_t Length = strlen(Menu->Query);
    size_t Added = strlen(Text);
    if (Length + Added >= sizeof(Menu->Query))
        return;

    memmove(Menu->Query + Menu->Cursor + Added, Menu->Query + Menu->Cursor, Length - Menu->Cursor + 1);
    memcpy(Menu->Query + Menu->Cursor, Text, Added);
    Menu->Cursor += Added;
    MenuFilter(Menu);
}

static void
MenuDeleteText(menu* Menu, uint32_t Begin, uint32_t End)
{
    memmove(Menu->Query + Begin, Menu->Query + End, strlen(Menu->Query + End) + 1);
    Menu->Cursor = Begin;
    MenuFilter(Menu);
}

static void
MenuMoveSelection(menu* Menu, int32_t Delta)
{
    if (!Menu->MatchCount)
        return;

    int32_t Selected = (int32_t)Menu->Selected + Delta;
    if (Selected < 0)
        Selected = 0;

    if ((uint32_t)Selected >= Menu->MatchCount)
        Selected = Menu->MatchCount - 1;

    Menu->Selected = Selected;
}

static void
MenuComplete(menu* Menu)
{
    if (!Menu->MatchCount)
        return;

    char* Name = Menu->Items[Menu->Matches[Menu->Selected]].Name;
    size_t Length = strlen(Name);
    if (Length >= sizeof(Menu->Query))
        return;

    memcpy(Menu->Query, Name, Length + 1);
    Menu->Cursor = (uint32_t)Length;
    MenuFilter(Menu);
}

static void
MenuScanBegin(menu* Menu, char* SearchPath)
{
    RewindAlloc(&Menu->Text);
    Menu->Count = 0;
    Menu->MatchCount = 0;
    Menu->SearchAt = SearchPath;
    Menu->Scanning = true;
    Menu->LaunchPending = false;
    Menu->Seen = 0;
    Menu->Probing = 0;
    ++Menu->Scan;
}

static void
MenuScanDirectory(menu* Menu)
{
    char* Begin = Menu->SearchAt;
    char* End = strchrnul(Begin, ':');
    size_t Length = (size_t)(End - Begin);
    Menu->SearchAt = *End ? End + 1 : End;
    if (!Length || Length >= sizeof(Menu->Directory))
        return;

    memcpy(Menu->Directory, Begin, Length);
    Menu->Directory[Length] = 0;
    Menu->Dir = opendir(Menu->Directory);
}

static menu_probe*
MenuFreeProbe(menu* Menu)
{
    for (uint32_t i = 0; i < MENU_PROBES; ++i) {
        if (Menu->Probes[i].State == IoUringRequest_None)
            return &Menu->Probes[i];
    }

    return nullptr;
}

static bool
MenuScanEntry(menu* Menu, menu_probe* Probe)
{
    dirent* Entry = readdir(Menu->Dir);
    if (!Entry) {
        closedir(Menu->Dir);
        Menu->Dir = nullptr;
        return true;
    }

    if (Entry->d_name[0] == '.' || Entry->d_type == DT_DIR)
        return true;

    char Path[MENU_PATH_CAPACITY + 256];
    int Size = snprintf(Path, sizeof(Path), "%s/%s", Menu->Directory, Entry->d_name);
    if (Size < 0 || (size_t)Size >= sizeof(Path))
        return true;

    Probe->Name = MenuSaveText(Menu, Entry->d_name);
    Probe->Path = MenuSaveText(Menu, Path);
    if (!Probe->Name || !Probe->Path || Menu->Seen == MENU_MAX_ITEMS)
        return false;

    Probe->Order = Menu->Seen++;
    Probe->Scan  = Menu->Scan;
    Probe->State = IoUringRequest_Pending;
    ++Menu->Probing;

    io_uring_sqe* Request = IoUringPush(IoUringEvent_MenuProbe, (uint32_t)(Probe - Menu->Probes), 0);
    Request->opcode = IORING_OP_STATX;
    Request->fd     = AT_FDCWD;
    Request->addr   = (uint64_t)Probe->Path;
    Request->len    = STATX_TYPE | STATX_MODE | STATX_UID | STATX_GID;
    Request->off    = (uint64_t)&Probe->Info;

    return true;
}

static bool
MenuExecutable(struct statx* Info)
{
    if (!S_ISREG(Info->stx_mode))
        return false;

    uid_t User = geteuid();
    if (!User)
        return Info->stx_mode & (S_IXUSR | S_IXGRP | S_IXOTH);

    if (Info->stx_uid == User)
        return Info->stx_mode & S_IXUSR;

    bool Group = Info->stx_mode & S_IXGRP;
    bool Other = Info->stx_mode & S_IXOTH;
    if (Group == Other)
        return Other;

    return Info->stx_gid == getegid() || group_member(Info->stx_gid) ? Group : Other;
}

static void
MenuCollectProbes(menu* Menu)
{
    for (uint32_t i = 0; i < MENU_PROBES; ++i) {
        menu_probe* Probe = &Menu->Probes[i];
        if (Probe->State != IoUringRequest_Done)
            continue;

        Probe->State = IoUringRequest_None;
        if (Probe->Scan != Menu->Scan || !Menu->Scanning)
            continue;

        --Menu->Probing;
        if (Probe->Result == 0 && MenuExecutable(&Probe->Info))
            Menu->Items[Menu->Count++] = menu_item{Probe->Name, Probe->Path, Probe->Order};
    }
}

static void
MenuScanEnd(menu* Menu)
{
    Menu->Scanning = false;

    qsort(Menu->Items, Menu->Count, sizeof(menu_item), MenuCompareItems);
    uint32_t Count = 0;
    for (uint32_t i = 0; i < Menu->Count; ++i) {
        if (Count && !strcmp(Menu->Items[i].Name, Menu->Items[Count - 1].Name))
            continue;

        Menu->Items[Count++] = Menu->Items[i];
    }

    Menu->Count = Count;
    MenuFilter(Menu);
}

static uint32_t
MenuScanWork(menu* Menu)
{
    if (!Menu->Scanning)
        return BackgroundWork_None;

    if (Menu->Dir || *Menu->SearchAt)
        return MenuFreeProbe(Menu) ? BackgroundWork_Scan : BackgroundWork_None;

    return Menu->Probing ? BackgroundWork_None : BackgroundWork_Sort;
}

static void
MenuScanStep(menu* Menu)
{
    if (!Menu->Dir) {
        MenuScanDirectory(Menu);
        return;
    }

    if (MenuScanEntry(Menu, MenuFreeProbe(Menu)))
        return;

    LOG("nyla-wm: menu is full, skipping the remaining programs");
    closedir(Menu->Dir);
    Menu->Dir = nullptr;
    Menu->SearchAt = Menu->SearchAt + strlen(Menu->SearchAt);
}

static void
MenuChanged(menu* Menu)
{
    App->RenderDirty = true;

    if (Menu->Selected < Menu->Scroll)
        Menu->Scroll = Menu->Selected;

    if (Menu->Selected >= Menu->Scroll + MENU_ROWS)
        Menu->Scroll = Menu->Selected - MENU_ROWS + 1;
}

static void
MenuBuildView(menu* Menu, menu_view* View)
{
    memset(View, 0, sizeof(*View));
    if (!Menu->Open)
        return;

    View->Open = true;
    View->Scanning = Menu->Scanning;
    View->Count = Menu->Scanning ? 0 : Menu->Count;
    View->MatchCount = Menu->MatchCount;
    View->Selected = Menu->Selected - Menu->Scroll;
    View->Rows = MIN(Menu->MatchCount - Menu->Scroll, (uint32_t)MENU_ROWS);
    View->Cursor = Menu->Cursor;
    memcpy(View->Query, Menu->Query, sizeof(View->Query));

    for (uint32_t i = 0; i < View->Rows; ++i)
        snprintf(View->Names[i], sizeof(View->Names[i]), "%s", Menu->Items[Menu->Matches[Menu->Scroll + i]].Name);
}

static void
MenuClose()
{
    menu* Menu = &App->Menu;
    if (!Menu->Open)
        return;

    if (Menu->Dir)
        closedir(Menu->Dir);

    Menu->Dir = nullptr;
    Menu->Scanning = false;
    Menu->Open = false;
    MenuChanged(Menu);
}

static void
MenuToggle()
{
    menu* Menu = &App->Menu;
    if (Menu->Open) {
        MenuClose();
        return;
    }

    char* SearchPath = getenv("PATH");
    if (!SearchPath || !*SearchPath)
        SearchPath = (char*)MENU_DEFAULT_PATH;

    Menu->Open = true;
    Menu->Selected = 0;
    Menu->Scroll = 0;
    Menu->Cursor = 0;
    memset(Menu->Query, 0, sizeof(Menu->Query));
    if (Menu->Compose)
        xkb_compose_state_reset(Menu->Compose);

    MenuScanBegin(Menu, SearchPath);
    MenuChanged(Menu);
}

static void
MenuLaunch(menu* Menu, bool Shell)
{
    Menu->LaunchPending = !Shell && Menu->Scanning;
    if (Menu->LaunchPending)
        return;

    if (Shell ? !Menu->Query[0] : !Menu->MatchCount)
        return;

    if (Shell) {
        const char* Argv[] = {"/bin/sh", "-c", Menu->Query, nullptr};
        LaunchProgram(Argv);
    } else {
        const char* Argv[] = {Menu->Items[Menu->Matches[Menu->Selected]].Path, nullptr};
        LaunchProgram(Argv);
    }

    MenuClose();
}

static void
MenuFinishScan()
{
    menu* Menu = &App->Menu;
    MenuScanEnd(Menu);
    MenuChanged(Menu);
    if (Menu->LaunchPending)
        MenuLaunch(Menu, false);
}

static void
MenuKey(menu* Menu, xkb_keysym_t Key, bool Ctrl, char* Text)
{
    if (Key == XKB_KEY_Up || (Ctrl && Key == XKB_KEY_p)) {
        MenuMoveSelection(Menu, -1);
    } else if (Key == XKB_KEY_Down || (Ctrl && Key == XKB_KEY_n)) {
        MenuMoveSelection(Menu, 1);
    } else if (Key == XKB_KEY_Page_Up) {
        MenuMoveSelection(Menu, -MENU_ROWS);
    } else if (Key == XKB_KEY_Page_Down) {
        MenuMoveSelection(Menu, MENU_ROWS);
    } else if (Key == XKB_KEY_Tab) {
        MenuComplete(Menu);
    } else if (Key == XKB_KEY_Left) {
        Menu->Cursor = PreviousChar(Menu->Query, Menu->Cursor);
    } else if (Key == XKB_KEY_Right) {
        Menu->Cursor = NextChar(Menu->Query, Menu->Cursor);
    } else if (Key == XKB_KEY_Home || (Ctrl && Key == XKB_KEY_a)) {
        Menu->Cursor = 0;
    } else if (Key == XKB_KEY_End || (Ctrl && Key == XKB_KEY_e)) {
        Menu->Cursor = (uint32_t)strlen(Menu->Query);
    } else if (Key == XKB_KEY_BackSpace) {
        MenuDeleteText(Menu, PreviousChar(Menu->Query, Menu->Cursor), Menu->Cursor);
    } else if (Key == XKB_KEY_Delete || (Ctrl && Key == XKB_KEY_d)) {
        MenuDeleteText(Menu, Menu->Cursor, NextChar(Menu->Query, Menu->Cursor));
    } else if (Ctrl && Key == XKB_KEY_u) {
        MenuDeleteText(Menu, 0, Menu->Cursor);
    } else if (Ctrl && Key == XKB_KEY_k) {
        MenuDeleteText(Menu, Menu->Cursor, (uint32_t)strlen(Menu->Query));
    } else if (Ctrl && Key == XKB_KEY_w) {
        uint32_t At = Menu->Cursor;
        while (At && Menu->Query[At - 1] == ' ')
            At = PreviousChar(Menu->Query, At);

        while (At && Menu->Query[At - 1] != ' ')
            At = PreviousChar(Menu->Query, At);

        MenuDeleteText(Menu, At, Menu->Cursor);
    } else if (!Ctrl && (uint8_t)Text[0] >= 32 && Text[0] != 127) {
        MenuInsertText(Menu, Text);
    }
}

static void
MenuPress(uint32_t Key, uint32_t Mods, bool Repeated)
{
    menu* Menu = &App->Menu;
    if (!Menu->Open || (Mods & (BindingMod_Super | BindingMod_Alt)))
        return;

    bool Ctrl = Mods & BindingMod_Ctrl;
    xkb_keysym_t Symbol = xkb_state_key_get_one_sym(App->Keyboard.State, Key + 8);
    char Text[128]{};
    int Size = xkb_state_key_get_utf8(App->Keyboard.State, Key + 8, Text, sizeof(Text));
    if (Size < 0 || (size_t)Size >= sizeof(Text))
        Text[0] = 0;

    if (Symbol == XKB_KEY_Escape || (Ctrl && (Symbol == XKB_KEY_c || Symbol == XKB_KEY_g))) {
        MenuClose();
        return;
    }

    if (Symbol == XKB_KEY_Return || Symbol == XKB_KEY_KP_Enter) {
        if (!Repeated)
            MenuLaunch(Menu, Mods & BindingMod_Shift);

        return;
    }

    Menu->LaunchPending = false;
    if (Menu->Compose && !Ctrl && !Repeated) {
        xkb_compose_state_feed(Menu->Compose, Symbol);
        xkb_compose_status Status = xkb_compose_state_get_status(Menu->Compose);
        if (Status == XKB_COMPOSE_COMPOSING)
            return;

        if (Status == XKB_COMPOSE_COMPOSED) {
            Size = xkb_compose_state_get_utf8(Menu->Compose, Text, sizeof(Text));
            if (Size < 0 || (size_t)Size >= sizeof(Text))
                Text[0] = 0;
        }

        if (Status == XKB_COMPOSE_COMPOSED || Status == XKB_COMPOSE_CANCELLED)
            xkb_compose_state_reset(Menu->Compose);

        if (Status == XKB_COMPOSE_CANCELLED)
            return;
    }

    MenuKey(Menu, Symbol, Ctrl, Text);
    MenuChanged(Menu);
}
