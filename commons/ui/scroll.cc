enum ui_scroll_axis
{
    UiScroll_Vertical,
    UiScroll_Horizontal,
};

enum ui_track_click
{
    UiTrack_Page,
    UiTrack_Jump,
};

struct ui_scroll_range
{
    double Offset;
    double Page;
    double Limit;
};

static double
UiScrollbar(ui_context* Ui, uint32_t Id, ui_rect Track, ui_scroll_range Range, ui_scroll_axis Axis, ui_track_click Click)
{
    double Limit = Range.Limit;
    double Page = Range.Page;
    UiRect(Ui, Track, Ui->Style.Scrollbar);
    bool Vertical = Axis == UiScroll_Vertical;
    double Length = Vertical ? Track.H : Track.W;
    if (Limit <= 0 || Page <= 0 || Length <= 0) {
        if (Ui->ActiveId == Id)
            Ui->ActiveId = 0;

        return 0;
    }

    double Offset = CLAMP(Range.Offset, 0.0, Limit);
    double Size = MIN(Length, MAX((double)Ui->Style.GrabMinSize, Length * Page / (Limit + Page)));
    double Travel = Length - Size;
    double Mouse = Vertical ? Ui->Mouse.y - Track.Y : Ui->Mouse.x - Track.X;
    double Start = Travel * Offset / Limit;
    bool Over = !Ui->DisabledDepth && UiMouseInRect(Ui, Track) && UiMouseInRect(Ui, Ui->Clip);
    bool Hot = Over && Mouse >= Start && Mouse < Start + Size;
    if (Over || Ui->ActiveId == Id)
        Ui->WantsMouse = true;

    if (Over && Ui->MousePressed[UiMouse_Left]) {
        if (Hot || Click == UiTrack_Jump) {
            Ui->ActiveId   = Id;
            Ui->ScrollGrab = Hot ? Mouse - Start : Size * 0.5f;
        } else {
            Offset = CLAMP(Offset + (Mouse < Start ? -Page : Page), 0.0, Limit);
        }
    }

    if (Ui->ActiveId == Id) {
        if (!Ui->DisabledDepth && Travel > 0 && (Ui->MouseDown[UiMouse_Left] || Ui->MouseReleased[UiMouse_Left]))
            Offset = CLAMP((Mouse - Ui->ScrollGrab) * Limit / Travel, 0.0, Limit);

        if (!Ui->MouseDown[UiMouse_Left] || Ui->DisabledDepth)
            Ui->ActiveId = 0;
    }

    float Position = (float)(Travel * Offset / Limit);
    ui_rect Thumb = Vertical ? ui_rect{Track.X + 1, Track.Y + Position, Track.W - 2, (float)Size}
                             : ui_rect{Track.X + Position, Track.Y + 1, (float)Size, Track.H - 2};
    uint32_t Grab = Ui->Style.ScrollbarGrab;
    if (Ui->ActiveId == Id)
        Grab = Ui->Style.ScrollbarGrabActive;
    else if (Hot)
        Grab = Ui->Style.ScrollbarGrabHot;

    UiGlossButton(Ui, Thumb, Grab, Ui->Style.ScrollbarRounding, false);
    return Offset;
}

static void
UiBeginScroll(ui_context* Ui, ui_scroll* State, ui_rect Rect, float ContentHeight)
{
    DASSERT(Ui->ScrollDepth < UI_MAX_SCROLL_DEPTH, "ui scroll stack overflow");

    float Requested = MAX(ContentHeight, 0.0f);
    if (ContentHeight <= 0.0f)
        ContentHeight = State->ContentHeight;

    float MaxOffset = MAX(0.0f, ContentHeight - Rect.H);

    State->Offset = CLAMP(State->Offset, 0.0f, MaxOffset);

    if (Ui->Wheel && MaxOffset > 0 && !Ui->DisabledDepth && UiMouseInRect(Ui, Rect) && UiMouseInRect(Ui, Ui->Clip)) {
        State->Offset = CLAMP(State->Offset - (float)Ui->Wheel * 40.0f, 0.0f, MaxOffset);
        Ui->Wheel      = 0;
        Ui->WantsMouse = true;
    }

    UiPushClipRect(Ui, Rect);

    ui_scroll_frame* Frame = &Ui->ScrollStack[Ui->ScrollDepth++];
    uint64_t Address = (uintptr_t)State;
    Frame->Scroll        = State;
    Frame->Id            = UiGetIdInt(Ui, (int32_t)(Address ^ (Address >> 32)));
    Frame->StartY        = Ui->Cursor.y;
    Frame->Rect          = Rect;
    Frame->ContentHeight = Requested;

    UiPushLayout(Ui, ui_rect{Rect.X + Ui->Style.ScrollbarWidth + Ui->PanelPadding,
                             Rect.Y + Ui->PanelPadding - State->Offset,
                             Rect.W - Ui->PanelPadding * 2.0f - Ui->Style.ScrollbarWidth,
                             ContentHeight + Ui->PanelPadding * 2.0f});
}

static void
UiBeginScroll(ui_context* Ui, const char* Name, ui_rect Rect, float ContentHeight)
{
    ui_scroll* Scroll = UiFindScroll(Ui, UiGetId(Ui, Name));
    UiBeginScroll(Ui, Scroll, Rect, ContentHeight);
}

static void
UiEndScroll(ui_context* Ui)
{
    DASSERT(Ui->ScrollDepth > 0, "ui scroll stack underflow");

    float MaxY = Ui->Layout.MaxPos.y;

    UiPopLayout(Ui);

    ui_scroll_frame* Frame = &Ui->ScrollStack[--Ui->ScrollDepth];
    ui_scroll* Scroll = Frame->Scroll;
    float Measured = MaxY - (Frame->Rect.Y + Ui->PanelPadding - Scroll->Offset) + Ui->PanelPadding;
    Scroll->ContentHeight = MAX(Frame->ContentHeight, Measured);

    float Limit = MAX(0.0f, Scroll->ContentHeight - Frame->Rect.H);
    if (Limit > 0.0f) {
        ui_rect Track{Frame->Rect.X, Frame->Rect.Y, Ui->Style.ScrollbarWidth, Frame->Rect.H};
        ui_scroll_range Range{Scroll->Offset, Frame->Rect.H, Limit};
        Scroll->Offset = (float)UiScrollbar(Ui, Frame->Id, Track, Range, UiScroll_Vertical, UiTrack_Page);
    } else {
        Scroll->Offset = 0;

        if (Ui->ActiveId == Frame->Id)
            Ui->ActiveId = 0;
    }

    UiPopClipRect(Ui);
    Ui->Cursor.y = Frame->StartY;
}

static void
UiBeginChild(ui_context* Ui, const char* Name, float2 Size, bool Border, float ContentHeight)
{
    if (Size.x <= 0.0f)
        Size.x = Ui->Layout.ContentMax.x - Ui->Cursor.x;

    if (Size.y <= 0.0f)
        Size.y = Ui->Layout.ContentMax.y - Ui->Cursor.y;

    UiItemSize(Ui, Size);

    ui_rect R = UiItemRect(Ui);
    int32_t Id = (int32_t)UiGetId(Ui, Name);

    if (Border)
        UiRectStroked(Ui, R, Ui->Style.Border, Ui->Style.ChildRounding, Ui->Style.ChildBorderSize);

    UiBeginScroll(Ui, Name, R, ContentHeight);
    UiPushIdInt(Ui, Id);
}

static void
UiEndChild(ui_context* Ui)
{
    UiPopId(Ui);
    UiEndScroll(Ui);
}
