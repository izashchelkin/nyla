static bool
RectEmpty(rect Rect)
{
    return !Rect.Width || !Rect.Height;
}

static rect
RectUnion(rect A, rect B)
{
    if (RectEmpty(A))
        return B;

    if (RectEmpty(B))
        return A;

    int32_t X0 = MIN(A.X, B.X);
    int32_t Y0 = MIN(A.Y, B.Y);
    int32_t X1 = MAX(A.X + (int32_t)A.Width, B.X + (int32_t)B.Width);
    int32_t Y1 = MAX(A.Y + (int32_t)A.Height, B.Y + (int32_t)B.Height);

    return rect{X0, Y0, (uint32_t)(X1 - X0), (uint32_t)(Y1 - Y0)};
}

static rect
RectClip(rect Rect, uint32_t Width, uint32_t Height)
{
    int32_t X0 = CLAMP(Rect.X, 0, (int32_t)Width);
    int32_t Y0 = CLAMP(Rect.Y, 0, (int32_t)Height);
    int32_t X1 = CLAMP((int64_t)Rect.X + Rect.Width, (int64_t)0, (int64_t)Width);
    int32_t Y1 = CLAMP((int64_t)Rect.Y + Rect.Height, (int64_t)0, (int64_t)Height);

    if (X1 <= X0 || Y1 <= Y0)
        return rect{};

    return rect{X0, Y0, (uint32_t)(X1 - X0), (uint32_t)(Y1 - Y0)};
}

static rect
RectIntersect(rect A, rect B)
{
    int64_t X0 = MAX((int64_t)A.X, (int64_t)B.X);
    int64_t Y0 = MAX((int64_t)A.Y, (int64_t)B.Y);
    int64_t X1 = MIN((int64_t)A.X + A.Width, (int64_t)B.X + B.Width);
    int64_t Y1 = MIN((int64_t)A.Y + A.Height, (int64_t)B.Y + B.Height);
    if (X1 <= X0 || Y1 <= Y0)
        return rect{};

    return rect{(int32_t)X0, (int32_t)Y0, (uint32_t)(X1 - X0), (uint32_t)(Y1 - Y0)};
}

static bool
RectsOverlap(rect A, rect B)
{
    return !RectEmpty(RectIntersect(A, B));
}

static bool
RectContains(rect Rect, double X, double Y)
{
    return X >= Rect.X && Y >= Rect.Y && X < (double)Rect.X + Rect.Width && Y < (double)Rect.Y + Rect.Height;
}

static rect
RectScale(rect Rect, float Scale)
{
    int32_t X0 = (int32_t)floorf((float)Rect.X * Scale + 0.5f);
    int32_t Y0 = (int32_t)floorf((float)Rect.Y * Scale + 0.5f);
    int32_t X1 = (int32_t)floorf(((float)Rect.X + (float)Rect.Width) * Scale + 0.5f);
    int32_t Y1 = (int32_t)floorf(((float)Rect.Y + (float)Rect.Height) * Scale + 0.5f);

    return rect{X0, Y0, (uint32_t)MAX(X1 - X0, 1), (uint32_t)MAX(Y1 - Y0, 1)};
}

static uint64_t
RectArea(rect Rect)
{
    return (uint64_t)Rect.Width * Rect.Height;
}

static void
RectListAdd(rect* List, uint32_t* Count, uint32_t Capacity, rect Rect)
{
    if (RectEmpty(Rect))
        return;

    for (;;) {
        uint32_t Merge = *Count;

        for (uint32_t i = 0; i < *Count && Merge == *Count; ++i) {
            if (RectsOverlap(Rect, List[i]))
                Merge = i;
        }

        if (Merge == *Count && *Count == Capacity) {
            uint64_t Best = UINT64_MAX;

            for (uint32_t i = 0; i < *Count; ++i) {
                uint64_t Growth = RectArea(RectUnion(Rect, List[i])) - RectArea(List[i]);
                if (Growth < Best) {
                    Best = Growth;
                    Merge = i;
                }
            }
        }

        if (Merge == *Count)
            break;

        Rect = RectUnion(Rect, List[Merge]);
        List[Merge] = List[--*Count];
    }

    List[(*Count)++] = Rect;
}

static uint32_t
ScreenScale(screen_info* Screen)
{
    return MAX(Screen->Scale120, 120u);
}

static uint32_t
ScreenLogicalWidth(screen_info* Screen)
{
    return Screen->Width * 120 / ScreenScale(Screen);
}

static uint32_t
ScreenLogicalHeight(screen_info* Screen)
{
    return Screen->Height * 120 / ScreenScale(Screen);
}

static uint32_t
ScreenDpi(uint32_t Width, uint32_t MmWidth)
{
    if (MmWidth < 100)
        return 96;

    uint32_t Physical = Width * 254 / (MmWidth * 10);

    return Physical >= 168 ? 192 : 96;
}

static layout_client*
LayoutClient(layout* Layout, uint16_t Id)
{
    DASSERT(Id && Id <= MAX_CLIENTS + MAX_SLOTS);

    return &Layout->Clients[Id - 1];
}

static client_stack*
LayoutActiveStack(layout* Layout)
{
    return &Layout->Stacks[Layout->ActiveStackIndex];
}

static int32_t
StackFind(client_stack* Stack, uint16_t Id)
{
    for (uint32_t i = 0; i < Stack->ClientsCount; ++i) {
        if (Stack->Clients[i] == Id)
            return (int32_t)i;
    }

    return -1;
}

static void
StackRemoveAt(client_stack* Stack, uint32_t Index)
{
    DASSERT(Index < Stack->ClientsCount);

    memmove(&Stack->Clients[Index], &Stack->Clients[Index + 1],
            (Stack->ClientsCount - Index - 1) * sizeof(Stack->Clients[0]));
    --Stack->ClientsCount;
}

static bool
LayoutIsWideScreen(layout* Layout)
{
    uint32_t Width = Layout->Monitor.Width;

    return MIN(BASE_CLIENT_WIDTH + BASE_CLIENT_WIDTH / 2, Width) < Width * 4 / 5;
}

static void
LayoutRecalcTiers(layout* Layout)
{
    uint32_t ViewW = Layout->Monitor.Width;
    uint32_t Base = BASE_CLIENT_WIDTH;
    uint32_t n = 0;
    Layout->Tiers[n++] = MAX(Base - Base / 4, 320u);
    Layout->Tiers[n++] = Base;

    if (LayoutIsWideScreen(Layout))
        Layout->Tiers[n++] = MIN(Base + Base / 2, ViewW);

    uint32_t FullW = ViewW > 40 ? ViewW - 40 : ViewW;
    if (Layout->Tiers[n - 1] != FullW)
        Layout->Tiers[n++] = FullW;

    for (uint32_t i = n; i < COUNT(Layout->Tiers); ++i)
        Layout->Tiers[i] = Layout->Tiers[n - 1];
}

static void
LayoutInit(layout* Layout)
{
    for (uint32_t i = 0; i < STACK_COUNT; ++i)
        Layout->Stacks[i].Flags |= STACK_FLAG_CENTER_SCROLL;
}

static void
LayoutSetMonitor(layout* Layout, rect Monitor, uint32_t BarHeight)
{
    rect Old = Layout->Monitor;
    if (Old.X != Monitor.X || Old.Y != Monitor.Y || Old.Width != Monitor.Width || Old.Height != Monitor.Height ||
        Layout->BarHeight != BarHeight)
        Layout->HoldScroll = false;

    Layout->Monitor = Monitor;
    Layout->BarHeight = BarHeight;
    LayoutRecalcTiers(Layout);
}

static uint32_t
LayoutBorderColor(layout* Layout)
{
    client_stack* Stack = LayoutActiveStack(Layout);

    if (Layout->Follow)
        return COLOR_ACTIVE_FOLLOW;

    if ((Stack->Flags & STACK_FLAG_ZOOM) || Stack->ClientsCount < 2)
        return COLOR_NONE;

    return COLOR_ACTIVE;
}

static void
LayoutAddClient(layout* Layout, uint16_t Id, uint16_t Parent)
{
    layout_client* Client = LayoutClient(Layout, Id);
    DASSERT(!Client->Used);

    *Client = layout_client{};
    Client->Used = true;
    Client->TierIndex = LayoutIsWideScreen(Layout) ? 2 : 1;

    client_stack* Current = LayoutActiveStack(Layout);
    client_stack* Stack = Current;
    if (Parent) {
        for (uint32_t i = 0; i < STACK_COUNT; ++i) {
            client_stack* Candidate = &Layout->Stacks[i];
            if (StackFind(Candidate, Parent) >= 0 && Candidate->ClientsCount < COUNT(Candidate->Clients)) {
                Stack = Candidate;
                break;
            }
        }
    }

    DASSERT(Stack->ClientsCount < COUNT(Stack->Clients));

    int32_t Active = Stack->ActiveClient ? StackFind(Stack, Stack->ActiveClient) : -1;
    uint32_t InsertIndex = Active >= 0 && Stack == Current ? (uint32_t)Active + 1 : Stack->ClientsCount;
    uint16_t* Inserted = INSERT(Stack->Clients, COUNT(Stack->Clients), Stack->ClientsCount, InsertIndex);
    *Inserted = Id;

    if (Stack == Current)
        Stack->ActiveClient = Id;

    Layout->Follow = false;
}

static void
LayoutAddSlot(layout* Layout, uint32_t StackIndex, bool FullWidth, pid_t Pid, const char* Program)
{
    DASSERT(StackIndex < STACK_COUNT && Layout->SlotsCount < MAX_SLOTS);

    uint16_t Id = (uint16_t)(MAX_CLIENTS + 1 + Layout->SlotsCount);
    window_slot* Slot = &Layout->Slots[Layout->SlotsCount++];
    Slot->Pid     = Pid;
    Slot->Program = Program;

    layout_client* Client = LayoutClient(Layout, Id);
    Client->Used = true;
    Client->TierIndex = FullWidth ? COUNT(Layout->Tiers) - 1 : LayoutIsWideScreen(Layout) ? 2 : 1;

    client_stack* Stack = &Layout->Stacks[StackIndex];
    Stack->Clients[Stack->ClientsCount++] = Id;
    if (!Stack->ActiveClient)
        Stack->ActiveClient = Id;
}

static bool
LayoutFillSlot(layout* Layout, uint16_t Id, pid_t Pid)
{
    for (uint32_t i = 0; i < Layout->SlotsCount; ++i) {
        uint16_t SlotId = (uint16_t)(MAX_CLIENTS + 1 + i);
        layout_client* Slot = LayoutClient(Layout, SlotId);
        if (!Slot->Used || Layout->Slots[i].Pid != Pid)
            continue;

        *LayoutClient(Layout, Id) = *Slot;
        Slot->Used = false;

        if (Layout->PreviousClient == SlotId)
            Layout->PreviousClient = Id;

        for (uint32_t s = 0; s < STACK_COUNT; ++s) {
            client_stack* Stack = &Layout->Stacks[s];
            int32_t Index = StackFind(Stack, SlotId);
            if (Index < 0)
                continue;

            Stack->Clients[Index] = Id;
            if (Stack->ActiveClient == SlotId)
                Stack->ActiveClient = Id;
        }

        return true;
    }

    return false;
}

static void
LayoutRemoveClient(layout* Layout, uint16_t Id)
{
    LayoutClient(Layout, Id)->Used = false;

    if (Layout->PreviousClient == Id)
        Layout->PreviousClient = 0;

    for (uint32_t s = 0; s < STACK_COUNT; ++s) {
        client_stack* Stack = &Layout->Stacks[s];
        int32_t Index = StackFind(Stack, Id);
        if (Index < 0)
            continue;

        Layout->Follow = false;
        Stack->Flags &= ~STACK_FLAG_ZOOM;
        StackRemoveAt(Stack, (uint32_t)Index);

        if (Stack->ActiveClient == Id) {
            Stack->ActiveClient = 0;

            if (Stack->ClientsCount > 0)
                Stack->ActiveClient = Stack->Clients[Index > 0 ? Index - 1 : 0];
        }

        return;
    }
}

static void
LayoutMoveStack(layout* Layout, int32_t Delta)
{
    Layout->PreviousClient = 0;

    uint32_t Old = Layout->ActiveStackIndex;
    uint32_t New = (uint32_t)(((int32_t)Old + STACK_COUNT + Delta) % STACK_COUNT);
    if (Old == New)
        return;

    client_stack* OldStack = &Layout->Stacks[Old];
    client_stack* NewStack = &Layout->Stacks[New];
    Layout->ActiveStackIndex = (uint8_t)New;

    if (!Layout->Follow || !OldStack->ActiveClient)
        return;

    uint16_t Moved = OldStack->ActiveClient;
    int32_t Index = StackFind(OldStack, Moved);
    DASSERT(Index >= 0 && NewStack->ClientsCount < COUNT(NewStack->Clients));

    StackRemoveAt(OldStack, (uint32_t)Index);
    OldStack->ActiveClient = OldStack->ClientsCount ? OldStack->Clients[0] : 0;
    OldStack->Flags &= ~STACK_FLAG_ZOOM;

    NewStack->Clients[NewStack->ClientsCount++] = Moved;
    NewStack->ActiveClient = Moved;
    NewStack->Flags &= ~STACK_FLAG_ZOOM;
}

static void
LayoutMoveLocal(layout* Layout, int32_t Delta, bool ClearZoom)
{
    Layout->PreviousClient = 0;

    client_stack* Stack = LayoutActiveStack(Layout);
    if (ClearZoom)
        Stack->Flags &= ~STACK_FLAG_ZOOM;

    if (Stack->ClientsCount == 0)
        return;

    if (!Stack->ActiveClient) {
        if (!Layout->Follow)
            Stack->ActiveClient = Stack->Clients[0];

        return;
    }

    int32_t Old = StackFind(Stack, Stack->ActiveClient);
    if (Old < 0 || Stack->ClientsCount < 2)
        return;

    int32_t Count = (int32_t)Stack->ClientsCount;
    int32_t New = (Old + Count + Delta) % Count;

    if (Layout->Follow) {
        uint16_t Swap = Stack->Clients[Old];
        Stack->Clients[Old] = Stack->Clients[New];
        Stack->Clients[New] = Swap;
    } else {
        Stack->ActiveClient = Stack->Clients[New];
    }
}

static void
LayoutActivate(layout* Layout, uint16_t Id)
{
    for (uint32_t s = 0; s < STACK_COUNT; ++s) {
        client_stack* Stack = &Layout->Stacks[s];
        if (StackFind(Stack, Id) < 0)
            continue;

        uint16_t Current = LayoutActiveStack(Layout)->ActiveClient;
        if (Current && Current != Id)
            Layout->PreviousClient = Current;

        Layout->ActiveStackIndex = (uint8_t)s;
        Stack->Flags &= ~STACK_FLAG_ZOOM;
        Stack->ActiveClient = Id;

        return;
    }
}

static void
LayoutActivatePrevious(layout* Layout)
{
    if (Layout->PreviousClient)
        LayoutActivate(Layout, Layout->PreviousClient);
}

static void
LayoutResizeActive(layout* Layout, int32_t Direction)
{
    client_stack* Stack = LayoutActiveStack(Layout);
    if (!Stack->ActiveClient)
        return;

    layout_client* Client = LayoutClient(Layout, Stack->ActiveClient);
    uint32_t Current = Layout->Tiers[Client->TierIndex];
    int32_t Next = (int32_t)Client->TierIndex + Direction;

    while (Next >= 0 && Next < (int32_t)COUNT(Layout->Tiers) && Layout->Tiers[Next] == Current)
        Next += Direction;

    if (Next < 0 || Next >= (int32_t)COUNT(Layout->Tiers))
        return;

    Client->TierIndex = (uint8_t)Next;
}

static void
LayoutToggleZoom(layout* Layout)
{
    LayoutActiveStack(Layout)->Flags ^= STACK_FLAG_ZOOM;
}

static void
LayoutToggleFollow(layout* Layout)
{
    client_stack* Stack = LayoutActiveStack(Layout);
    if (!Stack->ActiveClient) {
        Layout->Follow = false;
        return;
    }

    Layout->Follow = !Layout->Follow;
    if (!Layout->Follow)
        Stack->Flags &= ~STACK_FLAG_ZOOM;
}

static void
LayoutToggleCenterScroll(layout* Layout)
{
    client_stack* Stack = LayoutActiveStack(Layout);
    if (Stack->ActiveClient)
        Stack->Flags ^= STACK_FLAG_CENTER_SCROLL;
}

static rect
LayoutWorkArea(layout* Layout)
{
    rect Area = Layout->Monitor;
    if (Area.Height > Layout->BarHeight) {
        Area.Y += (int32_t)Layout->BarHeight;
        Area.Height -= Layout->BarHeight;
    }

    return Area;
}

static uint32_t
LayoutClientWidth(layout* Layout, layout_client* Client)
{
    uint32_t Width = MIN(Layout->Tiers[Client->TierIndex], Layout->Monitor.Width);
    if (Client->MaxWidth)
        Width = MIN(Width, Client->MaxWidth + 2 * BORDER_WIDTH);

    return MAX(Width, 100u);
}

static uint32_t
LayoutClientHeight(layout* Layout, layout_client* Client)
{
    uint32_t Height = LayoutWorkArea(Layout).Height;
    if (Client->MaxHeight)
        Height = MIN(Height, Client->MaxHeight + 2 * BORDER_WIDTH);

    return Height;
}

static void
LayoutArrange(layout* Layout)
{
    for (uint32_t i = 0; i < COUNT(Layout->Clients); ++i) {
        Layout->Clients[i].Visible = false;
        Layout->Clients[i].Zoomed = false;
    }

    client_stack* Stack = LayoutActiveStack(Layout);
    if (Stack->ClientsCount == 0)
        return;

    bool Zoomed = (Stack->Flags & STACK_FLAG_ZOOM) && Stack->ActiveClient;

    if (Zoomed) {
        layout_client* Client = LayoutClient(Layout, Stack->ActiveClient);
        Client->Bounds = Layout->Monitor;
        Client->Visible = true;
        Client->Zoomed = true;

        return;
    }

    rect Screen = LayoutWorkArea(Layout);
    int32_t ViewW = (int32_t)Screen.Width;
    uint32_t n = Stack->ClientsCount;
    int32_t Active = Stack->ActiveClient ? StackFind(Stack, Stack->ActiveClient) : -1;
    uint32_t ActiveIndex = Active >= 0 ? (uint32_t)Active : 0;

    int32_t WinX[COUNT(Stack->Clients)];
    uint32_t WinW[COUNT(Stack->Clients)];
    int32_t X = 0;

    for (uint32_t i = 0; i < n; ++i) {
        uint32_t Width = LayoutClientWidth(Layout, LayoutClient(Layout, Stack->Clients[i]));
        WinX[i] = X;
        WinW[i] = Width;
        X += (int32_t)Width;
    }

    int32_t ContentEnd = WinX[n - 1] + (int32_t)WinW[n - 1];
    int32_t Shift = LAYOUT_GAP;

    if ((Stack->Flags & STACK_FLAG_CENTER_SCROLL) && ContentEnd <= ViewW)
        Shift = (ViewW - ContentEnd) / 2;

    for (uint32_t i = 0; i < n; ++i)
        WinX[i] += Shift;

    ContentEnd += Shift;

    int32_t WinLeft = WinX[ActiveIndex];
    int32_t WinRight = WinLeft + (int32_t)WinW[ActiveIndex];
    int32_t Centered = WinLeft + (int32_t)WinW[ActiveIndex] / 2 - ViewW / 2;
    int32_t MaxScroll = MAX(0, ContentEnd + LAYOUT_GAP - ViewW);
    int32_t Scroll = Stack->ScrollOffset;

    if (Layout->HoldScroll) {
        Scroll = Stack->ScrollOffset;
    } else if (Stack->Flags & STACK_FLAG_CENTER_SCROLL) {
        Scroll = Centered;
    } else {
        int32_t Lo = WinRight - (ViewW - LAYOUT_GAP);
        int32_t Hi = WinLeft - LAYOUT_GAP;
        Scroll = Lo < Hi ? CLAMP(Scroll, Lo, Hi) : Centered;
        Scroll = CLAMP(Scroll, 0, MaxScroll);
    }

    Stack->ScrollOffset = Scroll;

    for (uint32_t i = 0; i < n; ++i) {
        layout_client* Client = LayoutClient(Layout, Stack->Clients[i]);
        uint32_t Height = LayoutClientHeight(Layout, Client);
        rect Bounds{Screen.X + WinX[i] - Scroll, Screen.Y + (int32_t)((Screen.Height - Height) / 2), WinW[i], Height};
        Client->Bounds = Bounds;
        Client->Visible = Bounds.X + (int32_t)Bounds.Width > Screen.X && Bounds.X < Screen.X + ViewW;
    }
}

static rect
LayoutContentRect(layout_client* Client)
{
    if (Client->Zoomed || Client->Bounds.Width <= 2 * BORDER_WIDTH || Client->Bounds.Height <= 2 * BORDER_WIDTH)
        return Client->Bounds;

    return rect{Client->Bounds.X + BORDER_WIDTH, Client->Bounds.Y + BORDER_WIDTH,
                Client->Bounds.Width - 2 * BORDER_WIDTH, Client->Bounds.Height - 2 * BORDER_WIDTH};
}

static client*
ActiveClient()
{
    uint16_t Id = LayoutActiveStack(&App->Layout)->ActiveClient;

    return Id && Id <= MAX_CLIENTS ? ClientFromId(Id) : nullptr;
}

static uint16_t
LayoutParentClient(uint32_t Handle)
{
    uint16_t Parent = 0;
    while (client* Client = ClientFromHandle(Handle)) {
        uint16_t Id = ClientId(Client);
        if (LayoutClient(&App->Layout, Id)->Used)
            Parent = Id;

        Handle = Client->Parent;
    }

    return Parent;
}

static void
LayoutEnter(client* Client)
{
    if (!LayoutFillSlot(&App->Layout, ClientId(Client), getsid(Client->Connection->Pid))) {
        LayoutAddClient(&App->Layout, ClientId(Client), LayoutParentClient(Client->Parent));
        App->Layout.HoldScroll = false;
    }

    App->LayoutDirty = true;
}

static void
LayoutLeave(client* Client)
{
    uint16_t Id = ClientId(Client);
    if (!LayoutClient(&App->Layout, Id)->Used)
        return;

    LayoutRemoveClient(&App->Layout, Id);
    App->Layout.HoldScroll = false;
    App->LayoutDirty = true;
}

static bool
OverviewPlace(uint16_t* Ids, uint32_t Count, rect Area, float Scale)
{
    layout* Layout = &App->Layout;
    rect* Thumbs = App->Overview.Thumbs;
    uint32_t RowStart = 0;
    uint32_t RowHeight = 0;
    uint32_t X = 0;
    uint32_t Y = 0;
    bool Fits = true;

    for (uint32_t i = 0; i <= Count; ++i) {
        bool Last = i == Count;
        uint32_t Width = 0;
        uint32_t Height = 0;
        if (!Last) {
            layout_client* Client = LayoutClient(Layout, Ids[i]);
            Width = MAX((uint32_t)((float)LayoutClientWidth(Layout, Client) * Scale), 1u);
            Height = MAX((uint32_t)((float)LayoutClientHeight(Layout, Client) * Scale), 1u);
            Fits = Fits && Width <= Area.Width;
        }

        if (X && (Last || X + Width > Area.Width)) {
            int32_t Shift = ((int32_t)Area.Width - (int32_t)(X - OVERVIEW_GAP)) / 2;
            for (uint32_t j = RowStart; j < i; ++j)
                Thumbs[Ids[j] - 1].X += Shift;

            Y += RowHeight + OVERVIEW_GAP;
            RowStart = i;
            RowHeight = 0;
            X = 0;
        }

        if (Last)
            break;

        Thumbs[Ids[i] - 1] = rect{Area.X + (int32_t)X, Area.Y + (int32_t)Y, Width, Height};
        RowHeight = MAX(RowHeight, Height);
        X += Width + OVERVIEW_GAP;
    }

    int32_t Shift = ((int32_t)Area.Height - (int32_t)(Y - OVERVIEW_GAP)) / 2;
    for (uint32_t i = 0; i < Count; ++i)
        Thumbs[Ids[i] - 1].Y += Shift;

    return Fits && Shift >= 0;
}

static void
OverviewArrange()
{
    layout* Layout = &App->Layout;
    memset(App->Overview.Thumbs, 0, sizeof(App->Overview.Thumbs));

    uint16_t Ids[MAX_CLIENTS + MAX_SLOTS];
    uint32_t Count = 0;
    for (uint32_t i = 0; i < STACK_COUNT; ++i) {
        client_stack* Stack = &Layout->Stacks[i];
        for (uint32_t j = 0; j < Stack->ClientsCount; ++j)
            Ids[Count++] = Stack->Clients[j];
    }

    if (!Count)
        return;

    rect Area = LayoutWorkArea(Layout);
    Area.X += OVERVIEW_GAP;
    Area.Y += OVERVIEW_GAP;
    Area.Width = Area.Width > 2 * OVERVIEW_GAP ? Area.Width - 2 * OVERVIEW_GAP : 1;
    Area.Height = Area.Height > 2 * OVERVIEW_GAP ? Area.Height - 2 * OVERVIEW_GAP : 1;

    float Low = 0;
    float High = 1;
    for (uint32_t i = 0; i < 12; ++i) {
        float Middle = (Low + High) * 0.5f;
        if (OverviewPlace(Ids, Count, Area, Middle)) {
            Low = Middle;
        } else {
            High = Middle;
        }
    }

    uint32_t Narrow = 0;
    uint32_t Wide = Area.Width;
    while (Wide - Narrow > 1) {
        uint32_t Middle = (Narrow + Wide) / 2;
        rect Balanced{Area.X + (int32_t)(Area.Width - Middle) / 2, Area.Y, Middle, Area.Height};
        if (OverviewPlace(Ids, Count, Balanced, Low)) {
            Wide = Middle;
        } else {
            Narrow = Middle;
        }
    }

    OverviewPlace(Ids, Count, rect{Area.X + (int32_t)(Area.Width - Wide) / 2, Area.Y, Wide, Area.Height}, Low);
}

static bool
OverviewCovers(surface_window* Window)
{
    for (uint32_t i = 0; App->Overview.Open && Window && i < MAX_WINDOWS; ++i) {
        if (Window->Client)
            return true;

        Window = WindowParent(Window);
    }

    return false;
}

static bool
OverviewSelect(double X, double Y)
{
    layout* Layout = &App->Layout;
    if (!App->Overview.Open || Layout->Follow)
        return false;

    for (uint32_t i = 0; i < STACK_COUNT; ++i) {
        client_stack* Stack = &Layout->Stacks[i];
        for (uint32_t j = 0; j < Stack->ClientsCount; ++j) {
            uint16_t Id = Stack->Clients[j];
            if (!RectContains(App->Overview.Thumbs[Id - 1], X, Y))
                continue;

            if (Stack->ActiveClient != Id)
                Stack->Flags &= ~STACK_FLAG_ZOOM;

            Stack->ActiveClient = Id;
            Layout->ActiveStackIndex = (uint8_t)i;
            Layout->PreviousClient = 0;

            return true;
        }
    }

    return false;
}

static int32_t
OverviewStackDelta(int32_t Direction)
{
    layout* Layout = &App->Layout;
    if (Layout->Follow && LayoutActiveStack(Layout)->ActiveClient)
        return Direction;

    for (int32_t i = 1; i < STACK_COUNT; ++i) {
        int32_t Delta = i * Direction;
        if (Layout->Stacks[(Layout->ActiveStackIndex + STACK_COUNT + Delta) % STACK_COUNT].ClientsCount)
            return Delta;
    }

    return 0;
}

static void
OverviewBuildView(overview_view* View)
{
    memset(View, 0, sizeof(*View));
    if (!App->Overview.Open || App->Lock.Serial)
        return;

    layout* Layout = &App->Layout;
    View->Open = true;
    View->Follow = Layout->Follow;
    View->Selected = LayoutActiveStack(Layout)->ActiveClient;
    memcpy(View->Thumbs, App->Overview.Thumbs, sizeof(View->Thumbs));

    for (uint32_t i = 0; i < STACK_COUNT; ++i) {
        client_stack* Stack = &Layout->Stacks[i];
        for (uint32_t j = 0; j < Stack->ClientsCount; ++j)
            View->Stacks[Stack->Clients[j] - 1] = (uint8_t)i;
    }
}
