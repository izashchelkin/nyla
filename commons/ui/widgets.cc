static bool
UiButtonBehavior(ui_context* Ui, uint32_t Id, ui_rect R, bool* OutHot, bool* OutHeld)
{
    Ui->LastId = Id;
    Ui->LastItemId = Id;

    if (Ui->DisabledDepth > 0) {
        if (Ui->ActiveId == Id)
            Ui->ActiveId = 0;

        if (OutHot)
            *OutHot = false;

        if (OutHeld)
            *OutHeld = false;

        return false;
    }

    if (Ui->NavOrderCount < UI_MAX_NAV)
        Ui->NavOrder[Ui->NavOrderCount++] = Id;

    if (Ui->NavFocusNext) {
        Ui->NavFocusNext = false;
        Ui->NavId = Id;
    }

    bool Hot = UiMouseInRect(Ui, R);
    bool WasActive = (Ui->ActiveId == Id);

    if (Hot) {
        Ui->HotId = Id;
        Ui->WantsMouse = true;
    }

    if (Hot && Ui->MousePressed[UiMouse_Left])
        Ui->ActiveId = Id;

    bool Clicked = false;

    if (Ui->ActiveId == Id && Ui->MouseReleased[UiMouse_Left]) {
        Clicked = Hot;
        Ui->ActiveId = 0;
    }

    if (Ui->NavId == Id && Ui->NavAccept)
        Clicked = true;

    if (OutHot)
        *OutHot = Hot;

    if (OutHeld)
        *OutHeld = WasActive || (Hot && Ui->MousePressed[UiMouse_Left]);

    return Clicked;
}

static void
UiDrawFocusRing(ui_context* Ui, ui_rect R)
{
    if (Ui->NavId != Ui->LastItemId)
        return;

    UiFrame(Ui, ui_rect{R.X - 1.0f, R.Y - 1.0f, R.W + 2.0f, R.H + 2.0f}, 1.0f, Ui->Style.NavHighlight);
}

static void
UiFrameBackground(ui_context* Ui, ui_rect R, uint32_t Id, bool Hot, bool Held)
{
    uint32_t Color = Ui->Style.Frame;

    if (Held || Ui->ActiveId == Id)
        Color = Ui->Style.FrameActive;
    else if (Hot)
        Color = Ui->Style.FrameHot;

    UiRect(Ui, R, Color);
}

static bool
UiButtonAt(ui_context* Ui, ui_rect R, const char* Label, const char* IdText)
{
    uint32_t Id = UiGetId(Ui, IdText ? IdText : Label);
    bool Hot = false;
    bool Held = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, &Held);
    uint32_t Background = Ui->Style.Button;

    if (Held)
        Background = Ui->Style.ButtonActive;
    else if (Hot)
        Background = Ui->Style.ButtonHot;

    UiGlossButton(Ui, R, Background, Ui->Style.FrameRounding, Held);
    UiTextCentered(Ui, R, 1.0f, Ui->Style.Text, Label);
    UiDrawFocusRing(Ui, R);

    return Clicked;
}

static bool
UiButton(ui_context* Ui, const char* Label)
{
    float2 Text = UiCalcTextSize(Ui, Label, 1.0f);
    float2 Size = float2{Text.x + Ui->Style.FramePaddingX * 2.0f, Text.y + Ui->Style.FramePaddingY * 2.0f};

    UiItemSize(Ui, Size);

    return UiButtonAt(Ui, UiItemRect(Ui), Label, nullptr);
}

static bool
UiSmallButton(ui_context* Ui, const char* Label)
{
    float2 Text = UiCalcTextSize(Ui, Label, 1.0f);
    float2 Size = float2{Text.x + 4.0f, Text.y + 2.0f};

    UiItemSize(Ui, Size);

    return UiButtonAt(Ui, UiItemRect(Ui), Label, nullptr);
}

static bool
UiInvisibleButton(ui_context* Ui, const char* Label, float2 Size)
{
    UiItemSize(Ui, Size);

    uint32_t Id = UiGetId(Ui, Label);

    return UiButtonBehavior(Ui, Id, UiItemRect(Ui), 0, 0);
}

static bool
UiSelectableAt(ui_context* Ui, ui_rect R, const char* Label, bool Selected,
               ui_selectable_flags Flags)
{
    uint32_t Id = UiGetId(Ui, Label);
    bool Hot = false;
    bool Held = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, &Held);
    uint32_t Background = Selected ? Ui->Style.Highlight : Ui->Style.Frame;

    if (Held)
        Background = Ui->Style.ButtonActive;
    else if (Hot)
        Background = Selected ? Ui->Style.Highlight : Ui->Style.Selection;

    if (Selected || Hot || Held)
        UiRectGloss(Ui, R, Background, Ui->Style.FrameRounding, false);
    else
        UiRectRounded(Ui, R, Background, Ui->Style.FrameRounding);

    uint32_t Text =
        (Flags & UiSelectable_Disabled) ? Ui->Style.TextDisabled : (Selected ? Ui->Style.HighlightText : Ui->Style.Text);

    UiText(Ui, R.X + 8.0f, R.Y + (R.H - Ui->Font.LineHeight) * 0.5f, 1.0f, Text, Label);
    UiDrawFocusRing(Ui, R);

    return Clicked;
}

static bool
UiSelectable(ui_context* Ui, const char* Label, bool Selected, ui_selectable_flags Flags)
{
    float2 Text = UiCalcTextSize(Ui, Label, 1.0f);
    float2 Size = float2{Ui->Layout.ContentMax.x - Ui->Layout.ContentMin.x, MAX(Ui->Style.FrameHeight, Text.y)};

    UiItemSize(Ui, Size);

    return UiSelectableAt(Ui, UiItemRect(Ui), Label, Selected, Flags);
}

static bool
UiIsItemHovered(ui_context* Ui)
{
    return Ui->HotId != 0 && Ui->HotId == Ui->LastId;
}

static bool
UiIsItemFocused(ui_context* Ui)
{
    return Ui->NavId != 0 && Ui->NavId == Ui->LastItemId;
}

static void
UiSetKeyboardFocusHere(ui_context* Ui)
{
    Ui->NavFocusNext = true;
}

static bool
UiCheckbox(ui_context* Ui, const char* Label, bool* Value)
{
    float Box = 16.0f;
    float2 Text = UiCalcTextSize(Ui, Label, 1.0f);
    float2 Size = float2{Box + 6.0f + Text.x, MAX(Box, Text.y)};

    UiItemSize(Ui, Size);

    ui_rect R = UiItemRect(Ui);
    uint32_t Id = UiGetId(Ui, Label);
    bool Hot = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, 0);
    if (Clicked)
        *Value = !*Value;

    UiRectGloss(Ui, ui_rect{R.X, R.Y, Box, Box}, Ui->Style.Frame, Ui->Style.FrameRounding, true);
    UiRectStroked(Ui, ui_rect{R.X, R.Y, Box, Box}, Ui->Style.Border, Ui->Style.FrameRounding,
                  Ui->Style.FrameBorderSize);

    if (*Value) {
        UiSegment(Ui, float2{R.X + 4.0f, R.Y + 8.0f}, float2{R.X + 7.0f, R.Y + 11.0f}, 2.0f, Ui->Style.CheckMark);
        UiSegment(Ui, float2{R.X + 7.0f, R.Y + 11.0f}, float2{R.X + 12.0f, R.Y + 5.0f}, 2.0f, Ui->Style.CheckMark);
    }

    UiText(Ui, R.X + Box + 6.0f, R.Y + (R.H - Text.y) * 0.5f, 1.0f, Ui->Style.Text, Label);
    UiDrawFocusRing(Ui, R);

    return Clicked;
}

static bool
UiRadioButton(ui_context* Ui, const char* Label, int* Value, int Button)
{
    float Box = 16.0f;
    float2 Text = UiCalcTextSize(Ui, Label, 1.0f);
    float2 Size = float2{Box + 6.0f + Text.x, MAX(Box, Text.y)};

    UiItemSize(Ui, Size);

    ui_rect R = UiItemRect(Ui);
    uint32_t Id = UiGetId(Ui, Label);
    bool Hot = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, 0);
    if (Clicked)
        *Value = Button;

    UiRectGloss(Ui, ui_rect{R.X, R.Y, Box, Box}, Ui->Style.Frame, Box * 0.5f, true);
    UiRectStroked(Ui, ui_rect{R.X, R.Y, Box, Box}, Ui->Style.Border, Box * 0.5f, Ui->Style.FrameBorderSize);

    if (*Value == Button)
        UiCircle(Ui, float2{R.X + Box * 0.5f, R.Y + Box * 0.5f}, Box * 0.25f, Ui->Style.CheckMark);

    UiText(Ui, R.X + Box + 6.0f, R.Y + (R.H - Text.y) * 0.5f, 1.0f, Ui->Style.Text, Label);
    UiDrawFocusRing(Ui, R);

    return Clicked;
}

static bool
UiSliderFloat(ui_context* Ui, const char* Label, float* Value, float Min, float Max)
{
    float Width = UiCalcItemWidth(Ui);
    UiItemSize(Ui, float2{Width, Ui->Style.FrameHeight});

    ui_rect R = UiItemRect(Ui);
    uint32_t Id = UiGetId(Ui, Label);
    bool Hot = false;
    bool Held = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, &Held);
    bool Changed = false;

    if (Held) {
        float T = CLAMP((Ui->Mouse.x - R.X) / R.W, 0.0f, 1.0f);
        float New = Min + T * (Max - Min);
        if (New != *Value) {
            *Value = New;
            Changed = true;
        }
    }

    if (Ui->NavId == Id) {
        float Step = (Max - Min) / 100.0f;

        if (Ui->Keys[Key_ArrowLeft] || Ui->Keys[Key_ArrowDown] || Ui->NavInput.x < -0.5f || Ui->NavInput.y < -0.5f) {
            *Value = CLAMP(*Value - Step, Min, Max);
            Changed = true;
        }

        if (Ui->Keys[Key_ArrowRight] || Ui->Keys[Key_ArrowUp] || Ui->NavInput.x > 0.5f || Ui->NavInput.y > 0.5f) {
            *Value = CLAMP(*Value + Step, Min, Max);
            Changed = true;
        }
    }

    float T = Max > Min ? CLAMP((*Value - Min) / (Max - Min), 0.0f, 1.0f) : 0.0f;

    UiRectRounded(Ui, R, Ui->Style.Frame, Ui->Style.FrameRounding);
    UiRectGloss(Ui, ui_rect{R.X, R.Y, R.W * T, R.H}, Held ? Ui->Style.Slider : Ui->Style.SliderGrab,
                Ui->Style.FrameRounding, false);

    UiRectStroked(Ui, R, Ui->Style.Border, Ui->Style.FrameRounding, Ui->Style.FrameBorderSize);

    char Buffer[128];
    snprintf(Buffer, sizeof(Buffer), "%s  %.2f", Label, *Value);
    UiTextCentered(Ui, R, 1.0f, Ui->Style.Text, Buffer);
    UiDrawFocusRing(Ui, R);

    (void)Clicked;

    return Changed;
}

static bool
UiSliderInt(ui_context* Ui, const char* Label, int* Value, int Min, int Max)
{
    float Width = UiCalcItemWidth(Ui);
    UiItemSize(Ui, float2{Width, Ui->Style.FrameHeight});

    ui_rect R = UiItemRect(Ui);
    uint32_t Id = UiGetId(Ui, Label);
    bool Hot = false;
    bool Held = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, &Held);
    bool Changed = false;

    if (Held) {
        float T = CLAMP((Ui->Mouse.x - R.X) / R.W, 0.0f, 1.0f);
        int New = Min + (int)(T * (float)(Max - Min) + 0.5f);
        if (New != *Value) {
            *Value = New;
            Changed = true;
        }
    }

    if (Ui->NavId == Id) {
        if (Ui->Keys[Key_ArrowLeft] || Ui->Keys[Key_ArrowDown]) {
            *Value = MAX(*Value - 1, Min);
            Changed = true;
        }

        if (Ui->Keys[Key_ArrowRight] || Ui->Keys[Key_ArrowUp]) {
            *Value = MIN(*Value + 1, Max);
            Changed = true;
        }
    }

    float T = Max > Min ? CLAMP((float)(*Value - Min) / (float)(Max - Min), 0.0f, 1.0f) : 0.0f;

    UiRectRounded(Ui, R, Ui->Style.Frame, Ui->Style.FrameRounding);
    UiRectGloss(Ui, ui_rect{R.X, R.Y, R.W * T, R.H}, Held ? Ui->Style.Slider : Ui->Style.SliderGrab,
                Ui->Style.FrameRounding, false);

    UiRectStroked(Ui, R, Ui->Style.Border, Ui->Style.FrameRounding, Ui->Style.FrameBorderSize);

    char Buffer[128];
    snprintf(Buffer, sizeof(Buffer), "%s  %d", Label, *Value);
    UiTextCentered(Ui, R, 1.0f, Ui->Style.Text, Buffer);
    UiDrawFocusRing(Ui, R);

    (void)Clicked;

    return Changed;
}

static bool
UiDragFloat(ui_context* Ui, const char* Label, float* Value, float Step, float Min, float Max, const char* Format)
{
    float Width = UiCalcItemWidth(Ui);
    UiItemSize(Ui, float2{Width, Ui->Style.FrameHeight});

    ui_rect R = UiItemRect(Ui);
    uint32_t Id = UiGetId(Ui, Label);
    bool Hot = false;
    bool Held = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, &Held);
    bool Changed = false;

    if (Hot && Ui->MousePressed[UiMouse_Left]) {
        Ui->DragStartX     = Ui->Mouse.x;
        Ui->DragStartValue = *Value;
    }

    if (Held) {
        float Speed = (Step > 0.0f ? Step : 0.01f);
        float New = Ui->DragStartValue + (Ui->Mouse.x - Ui->DragStartX) * Speed;

        New = CLAMP(New, Min, Max);
        if (New != *Value) {
            *Value = New;
            Changed = true;
        }
    }

    if (Ui->NavId == Id) {
        float S = Step > 0.0f ? Step : 0.01f;

        if (Ui->Keys[Key_ArrowLeft] || Ui->Keys[Key_ArrowDown]) {
            *Value = CLAMP(*Value - S, Min, Max);
            Changed = true;
        }

        if (Ui->Keys[Key_ArrowRight] || Ui->Keys[Key_ArrowUp]) {
            *Value = CLAMP(*Value + S, Min, Max);
            Changed = true;
        }
    }

    UiRectRounded(Ui, R, Held ? Ui->Style.FrameActive : (Hot ? Ui->Style.FrameHot : Ui->Style.Frame),
                  Ui->Style.FrameRounding);

    UiRectStroked(Ui, R, Ui->Style.Border, Ui->Style.FrameRounding, Ui->Style.FrameBorderSize);

    char Buffer[128];
    snprintf(Buffer, sizeof(Buffer), "%s  ", Label);

    if (Format)
        snprintf(Buffer + strlen(Buffer), sizeof(Buffer) - strlen(Buffer), Format, *Value);
    else
        snprintf(Buffer + strlen(Buffer), sizeof(Buffer) - strlen(Buffer), "%.2f", *Value);

    UiTextCentered(Ui, R, 1.0f, Ui->Style.Text, Buffer);
    UiDrawFocusRing(Ui, R);

    (void)Clicked;

    return Changed;
}

static bool
UiDragInt(ui_context* Ui, const char* Label, int* Value, float Step, int Min, int Max, const char* Format)
{
    float Width = UiCalcItemWidth(Ui);
    UiItemSize(Ui, float2{Width, Ui->Style.FrameHeight});

    ui_rect R = UiItemRect(Ui);
    uint32_t Id = UiGetId(Ui, Label);
    bool Hot = false;
    bool Held = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, &Held);
    bool Changed = false;

    if (Hot && Ui->MousePressed[UiMouse_Left]) {
        Ui->DragStartX   = Ui->Mouse.x;
        Ui->DragStartInt = *Value;
    }

    if (Held) {
        float Speed = (Step > 0.0f ? Step : 1.0f);
        int New = (int)((float)Ui->DragStartInt + (Ui->Mouse.x - Ui->DragStartX) * Speed + 0.5f);

        New = (int)CLAMP((float)New, (float)Min, (float)Max);
        if (New != *Value) {
            *Value = New;
            Changed = true;
        }
    }

    if (Ui->NavId == Id) {
        int S = Step > 0.0f ? (int)Step : 1;

        if (Ui->Keys[Key_ArrowLeft] || Ui->Keys[Key_ArrowDown]) {
            *Value = MAX(*Value - S, Min);
            Changed = true;
        }

        if (Ui->Keys[Key_ArrowRight] || Ui->Keys[Key_ArrowUp]) {
            *Value = MIN(*Value + S, Max);
            Changed = true;
        }
    }

    UiRectRounded(Ui, R, Held ? Ui->Style.FrameActive : (Hot ? Ui->Style.FrameHot : Ui->Style.Frame),
                  Ui->Style.FrameRounding);

    UiRectStroked(Ui, R, Ui->Style.Border, Ui->Style.FrameRounding, Ui->Style.FrameBorderSize);

    char Buffer[128];
    snprintf(Buffer, sizeof(Buffer), "%s  ", Label);
    snprintf(Buffer + strlen(Buffer), sizeof(Buffer) - strlen(Buffer), Format ? Format : "%d", *Value);
    UiTextCentered(Ui, R, 1.0f, Ui->Style.Text, Buffer);
    UiDrawFocusRing(Ui, R);

    (void)Clicked;

    return Changed;
}

static bool
UiDragFloat2(ui_context* Ui, const char* Label, float* Values, float Step, float Min, float Max, const char* Format)
{
    float Width = UiCalcItemWidth(Ui);
    float Part = (Width - Ui->Style.ItemSpacing) * 0.5f;
    bool Changed = false;

    for (int i = 0; i < 2; ++i) {
        UiPushIdInt(Ui, i);
        UiPushItemWidth(Ui, Part);
        Changed |= UiDragFloat(Ui, i == 0 ? Label : "", &Values[i], Step, Min, Max, Format);
        UiPopItemWidth(Ui);
        UiPopId(Ui);

        if (i == 0)
            UiSameLine(Ui, 0.0f, 0.0f);
    }

    return Changed;
}

static bool
UiDragFloat3(ui_context* Ui, const char* Label, float* Values, float Step, float Min, float Max, const char* Format)
{
    float Width = UiCalcItemWidth(Ui);
    float Part = (Width - Ui->Style.ItemSpacing * 2.0f) / 3.0f;
    bool Changed = false;

    for (int i = 0; i < 3; ++i) {
        UiPushIdInt(Ui, i);
        UiPushItemWidth(Ui, Part);
        Changed |= UiDragFloat(Ui, i == 0 ? Label : "", &Values[i], Step, Min, Max, Format);
        UiPopItemWidth(Ui);
        UiPopId(Ui);

        if (i < 2)
            UiSameLine(Ui, 0.0f, 0.0f);
    }

    return Changed;
}

static bool
UiDragFloat4(ui_context* Ui, const char* Label, float* Values, float Step, float Min, float Max, const char* Format)
{
    float Width = UiCalcItemWidth(Ui);
    float Part = (Width - Ui->Style.ItemSpacing * 3.0f) * 0.25f;
    bool Changed = false;

    for (int i = 0; i < 4; ++i) {
        UiPushIdInt(Ui, i);
        UiPushItemWidth(Ui, Part);
        Changed |= UiDragFloat(Ui, i == 0 ? Label : "", &Values[i], Step, Min, Max, Format);
        UiPopItemWidth(Ui);
        UiPopId(Ui);

        if (i < 3)
            UiSameLine(Ui, 0.0f, 0.0f);
    }

    return Changed;
}

static bool
UiDragInt2(ui_context* Ui, const char* Label, int* Values, float Step, int Min, int Max, const char* Format)
{
    float Width = UiCalcItemWidth(Ui);
    float Part = (Width - Ui->Style.ItemSpacing) * 0.5f;
    bool Changed = false;

    for (int i = 0; i < 2; ++i) {
        UiPushIdInt(Ui, i);
        UiPushItemWidth(Ui, Part);
        Changed |= UiDragInt(Ui, i == 0 ? Label : "", &Values[i], Step, Min, Max, Format);
        UiPopItemWidth(Ui);
        UiPopId(Ui);

        if (i == 0)
            UiSameLine(Ui, 0.0f, 0.0f);
    }

    return Changed;
}

static bool
UiSliderFloat2(ui_context* Ui, const char* Label, float* Values, float Min, float Max)
{
    float Width = UiCalcItemWidth(Ui);
    float Part = (Width - Ui->Style.ItemSpacing) * 0.5f;
    bool Changed = false;

    for (int i = 0; i < 2; ++i) {
        UiPushIdInt(Ui, i);
        UiPushItemWidth(Ui, Part);
        Changed |= UiSliderFloat(Ui, i == 0 ? Label : "", &Values[i], Min, Max);
        UiPopItemWidth(Ui);
        UiPopId(Ui);

        if (i == 0)
            UiSameLine(Ui, 0.0f, 0.0f);
    }

    return Changed;
}

static char
UiKeyChar(key Key, bool Shift)
{
    switch (Key) {
    case Key_A: {
        return Shift ? 'A' : 'a';
    } break;

    case Key_B: {
        return Shift ? 'B' : 'b';
    } break;

    case Key_C: {
        return Shift ? 'C' : 'c';
    } break;

    case Key_D: {
        return Shift ? 'D' : 'd';
    } break;

    case Key_E: {
        return Shift ? 'E' : 'e';
    } break;

    case Key_F: {
        return Shift ? 'F' : 'f';
    } break;

    case Key_G: {
        return Shift ? 'G' : 'g';
    } break;

    case Key_H: {
        return Shift ? 'H' : 'h';
    } break;

    case Key_I: {
        return Shift ? 'I' : 'i';
    } break;

    case Key_J: {
        return Shift ? 'J' : 'j';
    } break;

    case Key_K: {
        return Shift ? 'K' : 'k';
    } break;

    case Key_L: {
        return Shift ? 'L' : 'l';
    } break;

    case Key_M: {
        return Shift ? 'M' : 'm';
    } break;

    case Key_N: {
        return Shift ? 'N' : 'n';
    } break;

    case Key_O: {
        return Shift ? 'O' : 'o';
    } break;

    case Key_P: {
        return Shift ? 'P' : 'p';
    } break;

    case Key_Q: {
        return Shift ? 'Q' : 'q';
    } break;

    case Key_R: {
        return Shift ? 'R' : 'r';
    } break;

    case Key_S: {
        return Shift ? 'S' : 's';
    } break;

    case Key_T: {
        return Shift ? 'T' : 't';
    } break;

    case Key_U: {
        return Shift ? 'U' : 'u';
    } break;

    case Key_V: {
        return Shift ? 'V' : 'v';
    } break;

    case Key_W: {
        return Shift ? 'W' : 'w';
    } break;

    case Key_X: {
        return Shift ? 'X' : 'x';
    } break;

    case Key_Y: {
        return Shift ? 'Y' : 'y';
    } break;

    case Key_Z: {
        return Shift ? 'Z' : 'z';
    } break;

    case Key_0: {
        return Shift ? ')' : '0';
    } break;

    case Key_1: {
        return Shift ? '!' : '1';
    } break;

    case Key_2: {
        return Shift ? '@' : '2';
    } break;

    case Key_3: {
        return Shift ? '#' : '3';
    } break;

    case Key_4: {
        return Shift ? '$' : '4';
    } break;

    case Key_5: {
        return Shift ? '%' : '5';
    } break;

    case Key_6: {
        return Shift ? '^' : '6';
    } break;

    case Key_7: {
        return Shift ? '&' : '7';
    } break;

    case Key_8: {
        return Shift ? '*' : '8';
    } break;

    case Key_9: {
        return Shift ? '(' : '9';
    } break;

    case Key_Space: {
        return ' ';
    } break;

    case Key_Period: {
        return Shift ? '>' : '.';
    } break;

    case Key_Comma: {
        return Shift ? '<' : ',';
    } break;

    case Key_Minus: {
        return Shift ? '_' : '-';
    } break;

    case Key_Equal: {
        return Shift ? '+' : '=';
    } break;

    case Key_Slash: {
        return Shift ? '?' : '/';
    } break;

    case Key_Semicolon: {
        return Shift ? ':' : ';';
    } break;

    case Key_Apostrophe: {
        return Shift ? '"' : '\'';
    } break;

    case Key_LeftBracket: {
        return Shift ? '{' : '[';
    } break;

    case Key_RightBracket: {
        return Shift ? '}' : ']';
    } break;

    default: {
        return 0;
    } break;
    }
}

static void
UiDeleteRange(char* Buffer, int At, int Count)
{
    int Length = (int)strlen(Buffer);
    if (At < 0 || Count <= 0 || At >= Length)
        return;

    if (At + Count > Length)
        Count = Length - At;

    memmove(&Buffer[At], &Buffer[At + Count], (size_t)(Length - At - Count + 1));
}

static int
UiInputPrevious(const char* Buffer, int At)
{
    return At > 0 ? (int)UiClusterFloor(Buffer, (uint32_t)strlen(Buffer), (uint32_t)At - 1) : 0;
}

static int
UiInputNext(const char* Buffer, int At)
{
    int Length = (int)strlen(Buffer);

    return At < Length ? At + (int)UiTextCluster(Buffer + At, (uint32_t)(Length - At)).Size : Length;
}

static float
UiInputPrefixWidth(ui_context* Ui, const char* Buffer, int Count, ui_text_input_flags Flags)
{
    if (Flags & UiInput_Password)
        return UiTextWidth(Ui, "*", 1) * UiClusterCount(Buffer, (uint32_t)Count);

    return UiTextWidth(Ui, Buffer, (uint32_t)Count);
}

static int
UiInputIndexFromX(ui_context* Ui, ui_rect R, ui_input_state* State, const char* Buffer, float MouseX,
                  ui_text_input_flags Flags)
{
    int Length = (int)strlen(Buffer);
    float LocalX = MouseX - (R.X + Ui->Style.FramePaddingX) + State->ScrollX;
    float X = 0;

    for (int At = 0; At < Length;) {
        ui_cluster Cluster = UiTextCluster(Buffer + At, (uint32_t)(Length - At));
        float Advance = Flags & UiInput_Password ? UiTextWidth(Ui, "*", 1) : UiClusterAdvance(Ui, &Cluster);
        if (LocalX < X + Advance * 0.5f)
            return At;

        X += Advance;
        At += (int)Cluster.Size;
    }

    return Length;
}

static bool
UiEditText(ui_context* Ui, uint32_t Hash, ui_input_state* State, const char* Hint, char* Buffer,
           uint32_t Capacity, ui_text_input_flags Flags)
{
    int BufferLength = (int)strlen(Buffer);
    State->Cursor = CLAMP(State->Cursor, 0, BufferLength);
    State->Anchor = CLAMP(State->Anchor, 0, BufferLength);
    State->Cursor = (int)UiClusterFloor(Buffer, (uint32_t)BufferLength, (uint32_t)State->Cursor);
    State->Anchor = (int)UiClusterFloor(Buffer, (uint32_t)BufferLength, (uint32_t)State->Anchor);

    State->JustDeactivated = false;

    float Width = UiCalcItemWidth(Ui);
    float Height = Ui->Style.FrameHeight;
    UiItemSize(Ui, float2{Width, Height});

    ui_rect R = UiItemRect(Ui);
    Ui->LastItemId = Hash;

    bool Hot = UiMouseInRect(Ui, R);
    bool ReadOnly = (Flags & UiInput_ReadOnly) != 0;
    bool Changed = false;
    bool ReturnPressed = false;

    if (Hot) {
        Ui->HotId = Hash;
        Ui->WantsMouse = true;
    }

    if (Hot && Ui->MousePressed[UiMouse_Left] && !ReadOnly) {
        Ui->ActiveId = Hash;
        State->Cursor = UiInputIndexFromX(Ui, R, State, Buffer, Ui->Mouse.x, Flags);

        if (Flags & UiInput_AutoSelectAll) {
            State->Cursor = (int)strlen(Buffer);
            State->Anchor = 0;
        } else {
            State->Anchor = State->Cursor;
        }
    }

    bool Active = (Ui->ActiveId == Hash);
    if (Ui->MousePressed[UiMouse_Left] && !Hot && Active) {
        Ui->ActiveId = 0;
        State->JustDeactivated = true;
        Active = false;
    }

    if (Active && UiMouseInRect(Ui, R) && Ui->MouseDown[UiMouse_Left])
        State->Cursor = UiInputIndexFromX(Ui, R, State, Buffer, Ui->Mouse.x, Flags);

    if (Active) {
        Ui->WantsKeyboard = true;
        Ui->NavId = Hash;
    }

    if (Active && !ReadOnly) {
        bool Shift = Ui->Keys[Key_LeftShift] || Ui->Keys[Key_RightShift];
        bool Ctrl = Ui->Keys[Key_LeftCtrl] || Ui->Keys[Key_RightCtrl];
        int Length = (int)strlen(Buffer);

        int SelMin = MIN(State->Cursor, State->Anchor);
        int SelMax = MAX(State->Cursor, State->Anchor);
        bool HasSelection = SelMax > SelMin;

        if (Ctrl && Ui->KeyPressed[Key_A]) {
            State->Cursor = Length;
            State->Anchor = 0;
            HasSelection = Length > 0;
        }

        for (uint32_t Q = 0; Q < Ui->KeyQueueCount; ++Q) {
            uint32_t K = (uint32_t)Ui->KeyQueue[Q];
            if (K == Key_ArrowLeft || K == Key_ArrowRight) {
                int Dir = (K == Key_ArrowLeft) ? -1 : 1;

                if (HasSelection && !Shift) {
                    State->Cursor = (Dir < 0) ? SelMin : SelMax;
                } else if (Dir < 0) {
                    State->Cursor = UiInputPrevious(Buffer, State->Cursor);
                } else {
                    State->Cursor = UiInputNext(Buffer, State->Cursor);
                }

                if (!Shift)
                    State->Anchor = State->Cursor;
            } else if (K == Key_Home) {
                State->Cursor = 0;

                if (!Shift)
                    State->Anchor = 0;
            } else if (K == Key_End) {
                State->Cursor = Length;

                if (!Shift)
                    State->Anchor = Length;
            } else if (K == Key_Backspace) {
                if (HasSelection) {
                    UiDeleteRange(Buffer, SelMin, SelMax - SelMin);
                    State->Cursor = SelMin;
                    State->Anchor = SelMin;
                } else if (State->Cursor > 0) {
                    int Previous = UiInputPrevious(Buffer, State->Cursor);
                    UiDeleteRange(Buffer, Previous, State->Cursor - Previous);
                    State->Cursor = Previous;
                    State->Anchor = State->Cursor;
                }

                Length = (int)strlen(Buffer);
                Changed = true;
            } else if (K == Key_Delete) {
                if (HasSelection) {
                    UiDeleteRange(Buffer, SelMin, SelMax - SelMin);
                    State->Cursor = SelMin;
                    State->Anchor = SelMin;
                } else {
                    UiDeleteRange(Buffer, State->Cursor, UiInputNext(Buffer, State->Cursor) - State->Cursor);
                }

                Length = (int)strlen(Buffer);
                Changed = true;
            } else if (K == Key_Enter) {
                ReturnPressed = true;

                if (!(Flags & UiInput_EnterReturnsTrue)) {
                    Ui->ActiveId = 0;
                    State->JustDeactivated = true;
                }
            } else if (K == Key_Escape) {
                Ui->ActiveId = 0;
            } else if (K == Key_Tab) {
                Ui->ActiveId = 0;
                State->JustDeactivated = true;
            } else if (Ctrl) {
                continue;
            } else {
                char Ch = UiKeyChar((key)K, Shift);
                if (Ch == 0)
                    continue;

                if (Flags & UiInput_CharsUppercase) {
                    if (Ch >= 'a' && Ch <= 'z')
                        Ch = (char)(Ch - 'a' + 'A');
                }

                if (HasSelection) {
                    UiDeleteRange(Buffer, SelMin, SelMax - SelMin);
                    State->Cursor = SelMin;
                    State->Anchor = SelMin;
                    Length = (int)strlen(Buffer);
                    HasSelection = false;
                }

                if (Length + 1 < (int)Capacity) {
                    memmove(&Buffer[State->Cursor + 1], &Buffer[State->Cursor], (size_t)(Length - State->Cursor + 1));
                    Buffer[State->Cursor] = Ch;
                    State->Cursor++;
                    State->Anchor = State->Cursor;
                    Length++;
                    Changed = true;
                }
            }
        }

        int VisibleW = (int)(R.W - Ui->Style.FramePaddingX * 2.0f);
        float CaretX = UiInputPrefixWidth(Ui, Buffer, State->Cursor, Flags);
        if (CaretX - State->ScrollX > (float)VisibleW)
            State->ScrollX = CaretX - (float)VisibleW;

        if (CaretX - State->ScrollX < 0.0f)
            State->ScrollX = CaretX;
    }

    UiRectRounded(Ui, R, Ui->Style.Frame, Ui->Style.FrameRounding);
    UiRectStroked(Ui, R, Active ? Ui->Style.NavHighlight : Ui->Style.Border, Ui->Style.FrameRounding,
                  Ui->Style.FrameBorderSize);

    float TextX = R.X + Ui->Style.FramePaddingX - (Active ? State->ScrollX : 0.0f);
    float TextY = R.Y + (R.H - Ui->Font.LineHeight) * 0.5f;
    int Length = (int)strlen(Buffer);

    UiPushClipRect(Ui, ui_rect{R.X + 2.0f, R.Y + 2.0f, R.W - 4.0f, R.H - 4.0f});

    if (Active) {
        int SelMin = MIN(State->Cursor, State->Anchor);
        int SelMax = MAX(State->Cursor, State->Anchor);
        if (SelMax > SelMin) {
            UiRect(
                Ui,
                ui_rect{TextX + UiInputPrefixWidth(Ui, Buffer, SelMin, Flags), TextY,
                        UiInputPrefixWidth(Ui, Buffer, SelMax, Flags) - UiInputPrefixWidth(Ui, Buffer, SelMin, Flags),
                        Ui->Font.LineHeight},
                Ui->Style.Selection);
        }
    }

    if ((Flags & UiInput_Password) && Length > 0) {
        float Advance = UiTextWidth(Ui, "*", 1);
        uint32_t Count = UiClusterCount(Buffer, (uint32_t)Length);

        for (uint32_t i = 0; i < Count; ++i)
            UiTextRange(Ui, TextX + Advance * i, TextY, 1.0f, Ui->Style.Text, "*", 1);
    } else if (Buffer[0]) {
        UiText(Ui, TextX, TextY, 1.0f, Ui->Style.Text, Buffer);
    } else if (Hint) {
        UiText(Ui, TextX, TextY, 1.0f, Ui->Style.TextHint, Hint);
    }

    if (Active && ((Ui->FrameCount / 30) & 1) == 0) {
        float CaretX = TextX + UiInputPrefixWidth(Ui, Buffer, State->Cursor, Flags);
        UiRect(Ui, ui_rect{CaretX, TextY, 1.0f, Ui->Font.LineHeight}, Ui->Style.NavHighlight);
    }

    UiPopClipRect(Ui);
    UiDrawFocusRing(Ui, R);

    return Changed || (ReturnPressed && (Flags & UiInput_EnterReturnsTrue));
}

static bool
UiInputText(ui_context* Ui, const char* Id, const char* Hint, char* Buffer, uint32_t Capacity, ui_text_input_flags Flags)
{
    uint32_t Hash = UiGetId(Ui, Id);
    return UiEditText(Ui, Hash, UiFindInput(Ui, Hash), Hint, Buffer, Capacity, Flags);
}

static bool
UiTextInput(ui_context* Ui, const char* Label, char* Buffer, uint32_t Capacity)
{
    return UiInputText(Ui, Label, Label, Buffer, Capacity, UiInput_None);
}

static bool
UiInputInt(ui_context* Ui, const char* Label, int* Value, int Step, int Min, int Max)
{
    uint32_t Hash = UiGetId(Ui, Label);
    ui_input_state* State = UiFindInput(Ui, Hash);

    bool Active = (Ui->ActiveId == Hash);
    if (!Active || State->Text[0] == 0)
        snprintf(State->Text, sizeof(State->Text), "%d", *Value);

    bool Changed = UiEditText(Ui, Hash, State, Label, State->Text, sizeof(State->Text), UiInput_CharsUppercase);
    if ((Changed || State->JustDeactivated) && Ui->ActiveId != Hash) {
        int Parsed = atoi(State->Text);
        if (Parsed < Min) {
            Parsed = Min;
            snprintf(State->Text, sizeof(State->Text), "%d", Parsed);
        }

        if (Parsed > Max) {
            Parsed = Max;
            snprintf(State->Text, sizeof(State->Text), "%d", Parsed);
        }

        if (Parsed != *Value) {
            *Value = Parsed;

            return true;
        }

        return false;
    }

    return false;
}

static bool
UiProgressBar(ui_context* Ui, float Fraction, float2 Size, const char* Overlay)
{
    if (Size.x <= 0.0f)
        Size.x = UiCalcItemWidth(Ui);

    if (Size.y <= 0.0f)
        Size.y = Ui->Style.FrameHeight;

    UiItemSize(Ui, Size);

    ui_rect R = UiItemRect(Ui);
    Fraction = CLAMP(Fraction, 0.0f, 1.0f);

    UiRectRounded(Ui, R, Ui->Style.ProgressBackground, Ui->Style.FrameRounding);
    UiRectGloss(Ui, ui_rect{R.X, R.Y, R.W * Fraction, R.H}, Ui->Style.Progress, Ui->Style.FrameRounding, false);
    UiRectStroked(Ui, R, Ui->Style.Border, Ui->Style.FrameRounding, Ui->Style.FrameBorderSize);

    if (Overlay)
        UiTextCentered(Ui, R, 1.0f, Ui->Style.Text, Overlay);

    return Fraction > 0.0f;
}

static bool
UiCollapsingHeader(ui_context* Ui, const char* Label, bool DefaultOpen)
{
    uint32_t Id = UiGetId(Ui, Label);
    ui_value_state* State = UiFindValue(Ui, Id);
    if (State->Fresh && DefaultOpen)
        State->Value = 1;

    bool Open = State->Value != 0;
    float2 Text = UiCalcTextSize(Ui, Label, 1.0f);
    float2 Size = float2{Ui->Layout.ContentMax.x - Ui->Layout.ContentMin.x, Text.y + 6.0f};

    UiItemSize(Ui, Size);

    ui_rect R = UiItemRect(Ui);
    bool Hot = false;
    bool Held = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, &Held);
    if (Clicked)
        State->Value = Open ? 0 : 1;

    UiGlossButton(Ui, R, Held ? Ui->Style.HeaderActive : (Hot ? Ui->Style.HeaderHot : Ui->Style.Header),
                  Ui->Style.FrameRounding, Held);
    UiText(Ui, R.X + 6.0f, R.Y + 3.0f, 1.0f, Ui->Style.Text, Open ? "v" : ">");
    UiText(Ui, R.X + 18.0f, R.Y + 3.0f, 1.0f, Ui->Style.Text, Label);
    UiDrawFocusRing(Ui, R);

    return State->Value != 0;
}

static void
UiSetNextWindowPos(ui_context* Ui, float2 Pos)
{
    Ui->NextWindowPos = Pos;
    Ui->NextWindowPosSet = true;
}

static void
UiSetNextWindowSize(ui_context* Ui, float2 Size)
{
    Ui->NextWindowSize = Size;
    Ui->NextWindowSizeSet = true;
}

static ui_float*
UiFloatPush(ui_context* Ui)
{
    DASSERT(Ui->FloatDepth < UI_MAX_WINDOW_DEPTH, "ui float stack overflow");

    ui_float* F = &Ui->Floats[Ui->FloatDepth++];
    memset(F, 0, sizeof(*F));
    F->PopupIndex = -1;
    F->WindowIndex = -1;
    F->BackgroundBase = UI_NO_QUAD;
    F->BorderBase = UI_NO_QUAD;
    F->TitleBase = UI_NO_QUAD;

    return F;
}

static void
UiFloatBegin(ui_context* Ui, ui_float* F)
{
    if (F->Skip)
        return;

    float Pad = Ui->Style.WindowPadding;
    F->ContentOrigin = float2{F->Pos.x + Pad, F->Pos.y + F->TitleHeight + Pad};

    DASSERT(Ui->ClipDepth < UI_MAX_CLIP_DEPTH, "ui clip stack overflow");

    Ui->ClipStack[Ui->ClipDepth++] = Ui->Clip;
    Ui->Clip = UiScreenRect(Ui);

    float Rounding = F->Tooltip ? Ui->Style.FrameRounding
                                : (F->PopupIndex >= 0 ? Ui->Style.PopupRounding : Ui->Style.WindowRounding);

    float BorderSize = F->PopupIndex >= 0 ? Ui->Style.PopupBorderSize
                                          : (F->Tooltip ? Ui->Style.TooltipBorderSize : Ui->Style.WindowBorderSize);

    uint32_t Background = F->Tooltip ? Ui->Style.Tooltip : (F->PopupIndex >= 0 ? Ui->Style.Popup : Ui->Style.Panel);
    uint32_t Border =
        F->Tooltip ? Ui->Style.TooltipBorder : (F->PopupIndex >= 0 ? Ui->Style.PopupBorder : Ui->Style.PanelBorder);

    UiPushChunk(Ui);

    F->BackgroundBase = UiReserveQuad(Ui, Background, Rounding, 0.0f);

    if (F->TitleHeight > 0.0f) {
        F->TitleBase = UiReserveQuad(Ui, Background, Rounding, 0.0f);
        UiReserveQuad(Ui, Background, 0.0f, 0.0f);
    }

    F->BorderBase = UiReserveQuad(Ui, Border, Rounding, BorderSize);

    UiPushLayout(Ui, ui_rect{F->ContentOrigin.x, F->ContentOrigin.y, F->Size.x - Pad * 2.0f,
                             F->Size.y - F->TitleHeight - Pad * 2.0f});
}

static void
UiFloatEnd(ui_context* Ui, ui_float* F)
{
    Ui->FloatDepth--;

    if (F->Skip)
        return;

    ui_layout Child = Ui->Layout;
    UiPopLayout(Ui);

    if (F->AutoSize && !F->Collapsed) {
        float Pad = Ui->Style.WindowPadding;

        F->Size.x = MAX(F->Size.x, Child.MaxPos.x - F->ContentOrigin.x + Pad);
        F->Size.y = MAX(F->Size.y, Child.MaxPos.y - F->ContentOrigin.y + Pad);
    }

    if (F->Collapsed)
        F->Size.y = F->TitleHeight;

    ui_rect R{F->Pos.x, F->Pos.y, F->Size.x, F->Size.y};

    float Rounding = F->Tooltip ? Ui->Style.FrameRounding
                                : (F->PopupIndex >= 0 ? Ui->Style.PopupRounding : Ui->Style.WindowRounding);

    float BorderSize = F->PopupIndex >= 0 ? Ui->Style.PopupBorderSize
                                          : (F->Tooltip ? Ui->Style.TooltipBorderSize : Ui->Style.WindowBorderSize);

    uint32_t Border =
        F->Tooltip ? Ui->Style.TooltipBorder : (F->PopupIndex >= 0 ? Ui->Style.PopupBorder : Ui->Style.PanelBorder);

    UiPatchQuad(Ui, F->BackgroundBase, R, Rounding, 0.0f);
    UiPatchQuad(Ui, F->BorderBase, R, Rounding, BorderSize);

    if (F->TitleBase != UI_NO_QUAD && F->TitleBase + 7 < Ui->VertexCount) {
        float Half = F->TitleHeight * 0.5f;
        uint32_t Top = 0;
        uint32_t Bottom = 0;
        UiGlossColors(Ui, F->PopupIndex >= 0 ? Ui->Style.TitleBarActive : Ui->Style.TitleBar, false, &Top, &Bottom);

        uint32_t Middle = UiMix(Top, Bottom, 0.5f);
        uint32_t Colors[8] = {Top, Top, Bottom, Bottom, Middle, Middle, Bottom, Bottom};

        UiPatchQuad(Ui, F->TitleBase, ui_rect{R.X, R.Y, R.W, F->TitleHeight}, Rounding, 0.0f);
        UiPatchQuad(Ui, F->TitleBase + 4, F->Collapsed ? ui_rect{} : ui_rect{R.X, R.Y + Half, R.W, Half}, 0.0f, 0.0f);

        for (uint32_t i = 0; i < 8; ++i)
            Ui->Vertices[F->TitleBase + i].Color = UiVertexColor(Ui, Colors[i]);
    }

    UiPopChunk(Ui, F->Layer, F->Order);
    UiPopClipRect(Ui);
}

static void
UiOpenPopup(ui_context* Ui, const char* Id)
{
    uint32_t Hash = UiGetId(Ui, Id);
    ui_popup_state* State = UiFindPopup(Ui, Hash);

    State->Open = true;
    State->OpenedFrame = Ui->FrameCount;
    State->Order = ++Ui->NextOrder;

    if (Ui->NextPopupPosSet) {
        State->Pos = Ui->NextPopupPos;
        Ui->NextPopupPosSet = false;
    } else {
        State->Pos = Ui->Mouse;
    }

    if (Ui->NextPopupSizeSet) {
        if (Ui->NextPopupSize.x > 0.0f)
            State->Size.x = Ui->NextPopupSize.x;

        if (Ui->NextPopupSize.y > 0.0f)
            State->Size.y = Ui->NextPopupSize.y;

        Ui->NextPopupSizeSet = false;
    }
}

static void
UiCloseCurrentPopup(ui_context* Ui)
{
    if (Ui->FloatDepth == 0)
        return;

    int32_t Index = Ui->Floats[Ui->FloatDepth - 1].PopupIndex;
    if (Index >= 0)
        Ui->Popups[Index].Open = false;
}

static bool
UiBeginPopup(ui_context* Ui, const char* Id, ui_popup_flags Flags)
{
    uint32_t Hash = UiGetId(Ui, Id);
    ui_popup_state* State = UiFindPopup(Ui, Hash);
    if (!State->Open)
        return false;

    if (Flags & UiPopup_Modal)
        UiRect(Ui, UiScreenRect(Ui), Ui->Style.ModalDim);

    ui_float* F = UiFloatPush(Ui);
    F->Pos = State->Pos;
    F->Size = State->Size;
    F->AutoSize = true;
    F->Layer = 2;
    F->Order = State->Order;
    F->PopupIndex = (int32_t)(State - Ui->Popups);
    F->TitleHeight = 0.0f;

    UiPushIdStr(Ui, Id);
    F->IdPushed = true;
    UiFloatBegin(Ui, F);

    return true;
}

static void
UiEndPopup(ui_context* Ui)
{
    DASSERT(Ui->FloatDepth > 0, "ui popup stack underflow");

    ui_float* F = &Ui->Floats[Ui->FloatDepth - 1];
    int32_t Index = F->PopupIndex;
    float2 Pos = F->Pos;
    bool IdPushed = F->IdPushed;

    UiFloatEnd(Ui, F);

    if (IdPushed)
        UiPopId(Ui);

    if (Index < 0)
        return;

    ui_popup_state* State = &Ui->Popups[Index];
    State->Size = F->Size;

    bool Closed = State->OpenedFrame != Ui->FrameCount;
    if (Closed && Ui->MousePressed[UiMouse_Left] && !UiMouseInRect(Ui, ui_rect{Pos.x, Pos.y, F->Size.x, F->Size.y}))
        State->Open = false;

    if (Ui->NavCancel)
        State->Open = false;

    if (!State->Open)
        return;

    State->Pos = Pos;
}

static bool
UiBeginPopupContextItem(ui_context* Ui, const char* Id)
{
    if (Ui->MousePressed[UiMouse_Right] && Ui->LastItemId != 0) {
        Ui->NextPopupPos = Ui->Mouse;
        Ui->NextPopupPosSet = true;
        Ui->NextPopupSizeSet = false;
        UiOpenPopup(Ui, Id);
    }

    return UiBeginPopup(Ui, Id, UiPopup_None);
}

static void
UiSetItemDefaultFocus(ui_context* Ui)
{
    Ui->NavId = Ui->LastItemId;
}

static bool
UiBeginWindow(ui_context* Ui, const char* Name, ui_window_flags Flags)
{
    uint32_t Hash = UiGetId(Ui, Name);
    ui_window_state* W = UiFindWindow(Ui, Hash);

    if (Ui->NextWindowPosSet) {
        W->Pos = Ui->NextWindowPos;
        W->PositionSet = true;
        Ui->NextWindowPosSet = false;
    }

    if (Ui->NextWindowSizeSet) {
        if (Ui->NextWindowSize.x > 0.0f)
            W->Size.x = Ui->NextWindowSize.x;

        if (Ui->NextWindowSize.y > 0.0f)
            W->Size.y = Ui->NextWindowSize.y;

        Ui->NextWindowSizeSet = false;
    }

    if (!W->PositionSet) {
        float Cascade = 40.0f + 26.0f * (float)(W - Ui->Windows);
        W->Pos = float2{Cascade, Cascade};
        W->PositionSet = true;
    }

    float TitleHeight = (Flags & UiWindow_NoTitleBar) ? 0.0f : Ui->Style.WindowTitleHeight;

    ui_float* F = UiFloatPush(Ui);

    if (!W->Open) {
        F->Skip = true;

        return false;
    }

    float ButtonInset = 3.0f;
    float ButtonSize = MAX(TitleHeight - ButtonInset * 2.0f, 0.0f);
    ui_rect CollapseRect{W->Pos.x + ButtonInset, W->Pos.y + ButtonInset, ButtonSize, ButtonSize};
    ui_rect CloseRect{W->Pos.x + W->Size.x - ButtonInset - ButtonSize, W->Pos.y + ButtonInset, ButtonSize, ButtonSize};

    if (TitleHeight > 0.0f) {
        ui_rect TitleRect{W->Pos.x, W->Pos.y, W->Size.x, TitleHeight};
        uint32_t TitleId = Hash ^ 0x7A11E000u;

        bool InCollapse = UiMouseInRect(Ui, CollapseRect);
        bool InClose = !(Flags & UiWindow_NoClose) && UiMouseInRect(Ui, CloseRect);
        bool InTitle = UiMouseInRect(Ui, TitleRect);

        if (Ui->MousePressed[UiMouse_Left]) {
            if (InClose) {
                W->Open = false;
            } else if (InCollapse && !(Flags & UiWindow_NoCollapse)) {
                W->Collapsed = !W->Collapsed;
            } else if (InTitle && !(Flags & UiWindow_NoMove)) {
                Ui->ActiveId = TitleId;
                Ui->DragOffset = Ui->Mouse - W->Pos;
            }
        }

        if (Ui->ActiveId == TitleId) {
            if (Ui->MouseDown[UiMouse_Left] && !(Flags & UiWindow_NoMove))
                W->Pos = Ui->Mouse - Ui->DragOffset;
            else
                Ui->ActiveId = 0;
        }
    }

    ui_rect Screen = UiScreenRect(Ui);
    float Visible = W->Collapsed ? TitleHeight : W->Size.y;
    W->Pos.x = MAX(Screen.X, MIN(W->Pos.x, Screen.X + Screen.W - W->Size.x));
    W->Pos.y = MAX(Screen.Y, MIN(W->Pos.y, Screen.Y + Screen.H - Visible));

    if (!W->Open) {
        F->Skip = true;

        return false;
    }

    if (Ui->MousePressed[UiMouse_Left] && UiMouseInRect(Ui, ui_rect{W->Pos.x, W->Pos.y, W->Size.x, W->Size.y}) &&
        !(Flags & UiWindow_NoBringToFrontOnFocus))
        W->Order = ++Ui->NextOrder;

    F->Pos = W->Pos;
    F->Size = W->Size;
    F->TitleHeight = TitleHeight;
    F->Layer = 1;
    F->Order = W->Order;
    F->WindowIndex = (int32_t)(W - Ui->Windows);
    F->AutoSize = (Flags & UiWindow_AlwaysAutoResize) != 0;
    F->Collapsed = W->Collapsed;

    UiPushIdStr(Ui, Name);
    F->IdPushed = true;
    UiFloatBegin(Ui, F);

    if (TitleHeight > 0.0f) {
        CollapseRect = ui_rect{W->Pos.x + ButtonInset, W->Pos.y + ButtonInset, ButtonSize, ButtonSize};
        CloseRect = ui_rect{W->Pos.x + W->Size.x - ButtonInset - ButtonSize, W->Pos.y + ButtonInset, ButtonSize,
                            ButtonSize};

        float TitleX = W->Pos.x + ButtonInset * 2.0f;
        if (!(Flags & UiWindow_NoCollapse))
            TitleX += ButtonSize + ButtonInset;

        UiText(Ui, TitleX, W->Pos.y + (TitleHeight - Ui->Font.LineHeight) * 0.5f, 1.0f, Ui->Style.TitleText, Name);

        if (!(Flags & UiWindow_NoCollapse)) {
            bool Hot = UiMouseInRect(Ui, CollapseRect);
            if (Hot)
                UiGlossButton(Ui, CollapseRect, Ui->Style.ButtonHot, Ui->Style.FrameRounding, false);

            UiTextCentered(Ui, CollapseRect, 1.0f, Hot ? Ui->Style.Text : Ui->Style.TitleText,
                           W->Collapsed ? ">" : "v");
        }

        if (!(Flags & UiWindow_NoClose)) {
            bool Hot = UiMouseInRect(Ui, CloseRect);
            if (Hot)
                UiGlossButton(Ui, CloseRect, Ui->Style.ButtonHot, Ui->Style.FrameRounding, false);

            UiTextCentered(Ui, CloseRect, 1.0f, Hot ? Ui->Style.Text : Ui->Style.TitleText, "x");
        }
    }

    return !W->Collapsed;
}

static void
UiEndWindow(ui_context* Ui)
{

    ui_float* F = &Ui->Floats[Ui->FloatDepth - 1];
    int32_t Index = F->WindowIndex;
    bool Collapsed = F->Collapsed;
    bool IdPushed = F->IdPushed;

    UiFloatEnd(Ui, F);

    if (IdPushed)
        UiPopId(Ui);

    if (Index < 0)
        return;

    ui_window_state* W = &Ui->Windows[Index];
    W->Size = F->Size;

    if (Collapsed)
        W->Size.y = Ui->Style.WindowTitleHeight;

    W->Pos = F->Pos;
}

static bool
UiBeginCombo(ui_context* Ui, const char* Label, const char* Preview)
{
    float Width = UiCalcItemWidth(Ui);
    UiItemSize(Ui, float2{Width, Ui->Style.FrameHeight});

    ui_rect R = UiItemRect(Ui);
    uint32_t Id = UiGetId(Ui, Label);
    bool Hot = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, 0);

    UiRectRounded(Ui, R, Hot ? Ui->Style.FrameHot : Ui->Style.Frame, Ui->Style.FrameRounding);
    UiRectStroked(Ui, R, Ui->Style.Border, Ui->Style.FrameRounding, Ui->Style.FrameBorderSize);
    float TextY = R.Y + (R.H - Ui->Font.LineHeight) * 0.5f;

    UiText(Ui, R.X + 6.0f, TextY, 1.0f, Preview ? Ui->Style.Text : Ui->Style.TextHint,
           Preview && Preview[0] ? Preview : "...");

    ui_rect Drop{R.X + R.W - R.H + 2.0f, R.Y + 2.0f, R.H - 4.0f, R.H - 4.0f};
    UiGlossButton(Ui, Drop, Hot ? Ui->Style.ButtonHot : Ui->Style.Button, Ui->Style.FrameRounding, false);
    UiTextCentered(Ui, Drop, 1.0f, Ui->Style.Text, "v");
    UiDrawFocusRing(Ui, R);

    if (Clicked) {
        Ui->NextPopupPos = float2{R.X, R.Y + R.H};
        Ui->NextPopupPosSet = true;
        Ui->NextPopupSize = float2{R.W, 0.0f};
        Ui->NextPopupSizeSet = true;
        UiOpenPopup(Ui, Label);
    }

    return UiBeginPopup(Ui, Label, UiPopup_None);
}

static void
UiEndCombo(ui_context* Ui)
{
    UiEndPopup(Ui);
}

static bool
UiCombo(ui_context* Ui, const char* Label, int* Current, const char* const* Items, int Count)
{
    char Preview[256];
    Preview[0] = 0;

    if (*Current >= 0 && *Current < Count)
        snprintf(Preview, sizeof(Preview), "%s", Items[*Current]);

    bool Changed = false;

    if (UiBeginCombo(Ui, Label, Preview)) {
        for (int i = 0; i < Count; ++i) {
            bool Selected = (i == *Current);
            if (UiSelectable(Ui, Items[i], Selected, UiSelectable_None)) {
                *Current = i;
                UiCloseCurrentPopup(Ui);
                Changed = true;
            }

            if (Selected)
                UiSetItemDefaultFocus(Ui);
        }

        UiEndCombo(Ui);
    }

    return Changed;
}

static bool
UiBeginTabBar(ui_context* Ui, const char* Name)
{
    UiPushIdStr(Ui, Name);

    uint32_t Id = Ui->IdStack[Ui->IdStackCount - 1];

    Ui->TabBarStateId = Id;
    Ui->TabIndex = 0;
    Ui->TabRowY = Ui->Cursor.y;
    Ui->InTabBar = true;

    return true;
}

static bool
UiBeginTabItem(ui_context* Ui, const char* Label)
{
    uint32_t StateId = Ui->TabBarStateId;
    ui_value_state* State = UiFindValue(Ui, StateId);
    int Index = Ui->TabIndex++;
    bool Selected = (State->Value == Index);

    if (Index > 0)
        UiSameLine(Ui, 0.0f, -1.0f);

    float2 Text = UiCalcTextSize(Ui, Label, 1.0f);
    float TabHeight = Ui->Font.LineHeight + 8.0f;

    UiItemSize(Ui, float2{Text.x + 20.0f, TabHeight});

    ui_rect R = UiItemRect(Ui);
    uint32_t Id = UiGetId(Ui, Label);
    bool Hot = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, 0);
    if (Clicked)
        State->Value = Index;

    if (Selected)
        UiRectRounded(Ui, R, Ui->Style.TabActive, Ui->Style.TabRounding);
    else
        UiRectGloss(Ui, R, Hot ? Ui->Style.TabHot : Ui->Style.Tab, Ui->Style.TabRounding, false);

    UiRectStroked(Ui, R, Ui->Style.Border, Ui->Style.TabRounding, Ui->Style.FrameBorderSize);

    UiTextCentered(Ui, R, 1.0f, Selected ? Ui->Style.Text : Ui->Style.TextDisabled, Label);

    if (!Selected)
        return false;

    UiPushLayout(Ui,
                 ui_rect{Ui->Layout.ContentMin.x, R.Y + R.H + 4.0f, Ui->Layout.ContentMax.x - Ui->Layout.ContentMin.x,
                         Ui->Layout.ContentMax.y - (R.Y + R.H + 4.0f)});

    return true;
}

static void
UiEndTabItem(ui_context* Ui)
{
    float MaxY = Ui->Layout.MaxPos.y;
    UiPopLayout(Ui);
    Ui->Layout.MaxPos.y = MAX(Ui->Layout.MaxPos.y, MaxY);
}

static void
UiEndTabBar(ui_context* Ui)
{
    Ui->InTabBar = false;
    Ui->Cursor.x = Ui->Layout.LineStartX;
    Ui->Cursor.y = Ui->Layout.MaxPos.y + Ui->Style.ItemSpacing;
    Ui->Layout.LineTop = Ui->Cursor.y;
    Ui->Layout.LineHeight = 0.0f;
    UiPopId(Ui);
}

static bool
UiBeginMenuBar(ui_context* Ui)
{
    UiPushIdStr(Ui, "##menubar");

    Ui->InMenuBar = true;
    Ui->MenuIndex = 0;

    return true;
}

static void
UiEndMenuBar(ui_context* Ui)
{
    Ui->InMenuBar = false;
    UiPopId(Ui);
    UiNewLine(Ui);
    UiSeparator(Ui);
}

static bool
UiBeginMenu(ui_context* Ui, const char* Label)
{
    if (Ui->MenuIndex++ > 0)
        UiSameLine(Ui, 0.0f, -1.0f);

    float2 Text = UiCalcTextSize(Ui, Label, 1.0f);

    UiItemSize(Ui, float2{Text.x + 16.0f, Ui->Style.FrameHeight});

    ui_rect R = UiItemRect(Ui);
    uint32_t Id = UiGetId(Ui, Label);
    bool Hot = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, 0);

    UiRect(Ui, R, Hot ? Ui->Style.ButtonHot : Ui->Style.Button);
    UiTextCentered(Ui, R, 1.0f, Ui->Style.Text, Label);

    if (Clicked) {
        Ui->NextPopupPos = float2{R.X, R.Y + R.H};
        Ui->NextPopupPosSet = true;
        Ui->NextPopupSize = float2{Text.x + 60.0f, 0.0f};
        Ui->NextPopupSizeSet = true;
        UiOpenPopup(Ui, Label);
    }

    return UiBeginPopup(Ui, Label, UiPopup_None);
}

static void
UiEndMenu(ui_context* Ui)
{
    UiEndPopup(Ui);
}

static bool
UiMenuItem(ui_context* Ui, const char* Label, const char* Shortcut, bool Selected, bool Enabled)
{
    float Width = Ui->Layout.ContentMax.x - Ui->Layout.ContentMin.x;
    UiItemSize(Ui, float2{Width, Ui->Style.FrameHeight});

    ui_rect R = UiItemRect(Ui);
    uint32_t Id = UiGetId(Ui, Label);
    bool Hot = false;
    bool Clicked = Enabled ? UiButtonBehavior(Ui, Id, R, &Hot, 0) : false;

    if (Selected)
        UiRectRounded(Ui, R, Ui->Style.FrameActive, Ui->Style.FrameRounding);
    else if (Hot && Enabled)
        UiRectRounded(Ui, R, Ui->Style.FrameHot, Ui->Style.FrameRounding);

    float TextY = R.Y + (R.H - Ui->Font.LineHeight) * 0.5f;

    UiText(Ui, R.X + 8.0f, TextY, 1.0f, Enabled ? Ui->Style.Text : Ui->Style.TextDisabled, Label);

    if (Shortcut) {
        float2 Extent = UiCalcTextSize(Ui, Shortcut, 1.0f);
        UiText(Ui, R.X + R.W - Extent.x - 8.0f, TextY, 1.0f, Ui->Style.TextDisabled, Shortcut);
    }

    if (Clicked)
        UiCloseCurrentPopup(Ui);

    return Clicked;
}

static void
UiBeginPanel(ui_context* Ui, const char* Name, ui_rect Rect, uint32_t Background, uint32_t Border,
             float BorderThickness)
{
    (void)Name;

    Ui->Panel = Rect;
    Ui->PanelPadding = Ui->Style.PanelPadding;

    if (Background) {
        if (BorderThickness > 0.0f)
            UiRectRounded(Ui, Rect, Background, Ui->Style.PopupRounding);
        else
            UiRect(Ui, Rect, Background);
    }

    if (BorderThickness > 0.0f)
        UiRectStroked(Ui, Rect, Border, Ui->Style.PopupRounding, BorderThickness);

    UiPushClipRect(Ui, Rect);
    UiPushLayout(Ui, ui_rect{Rect.X + Ui->PanelPadding, Rect.Y + Ui->PanelPadding, Rect.W - Ui->PanelPadding * 2.0f,
                             Rect.H - Ui->PanelPadding * 2.0f});
}

static void
UiEndPanel(ui_context* Ui)
{
    Ui->Panel = ui_rect{};
    UiPopLayout(Ui);
    UiPopClipRect(Ui);
}

static uint32_t
UiColorF(float R, float G, float B, float A)
{
    return UiColor((uint32_t)CLAMP(R * 255.0f + 0.5f, 0.0f, 255.0f), (uint32_t)CLAMP(G * 255.0f + 0.5f, 0.0f, 255.0f),
                   (uint32_t)CLAMP(B * 255.0f + 0.5f, 0.0f, 255.0f), (uint32_t)CLAMP(A * 255.0f + 0.5f, 0.0f, 255.0f));
}

static void
UiDrawCheckerboard(ui_context* Ui, ui_rect R, float Cell)
{
    uint32_t Dark = UI_HEX(0x30363C);
    uint32_t Light = UI_HEX(0x4A5258);

    UiPushClipRect(Ui, R);
    UiRect(Ui, R, Light);

    int32_t CountX = (int32_t)Ceil32(R.W / Cell);
    int32_t CountY = (int32_t)Ceil32(R.H / Cell);

    if (CountX > 64)
        CountX = 64;

    if (CountY > 64)
        CountY = 64;

    for (int32_t Y = 0; Y < CountY; ++Y) {
        for (int32_t X = 0; X < CountX; ++X) {
            if (((X + Y) & 1) == 0)
                continue;

            UiRect(Ui, ui_rect{R.X + (float)X * Cell, R.Y + (float)Y * Cell, Cell, Cell}, Dark);
        }
    }

    UiPopClipRect(Ui);
}

static bool
UiInputFloat(ui_context* Ui, const char* Label, float* Value, float Step, float Min, float Max, const char* Format)
{
    uint32_t Hash = UiGetId(Ui, Label);
    ui_input_state* State = UiFindInput(Ui, Hash);
    bool Active = (Ui->ActiveId == Hash);
    if (!Active || State->Text[0] == 0) {
        if (Format)
            snprintf(State->Text, sizeof(State->Text), Format, *Value);
        else
            snprintf(State->Text, sizeof(State->Text), "%.3f", *Value);
    }

    bool Changed = UiEditText(Ui, Hash, State, Label, State->Text, sizeof(State->Text), UiInput_None);
    if ((Changed || State->JustDeactivated) && Ui->ActiveId != Hash) {
        float Parsed = CLAMP((float)atof(State->Text), Min, Max);
        if (Parsed != *Value) {
            *Value = Parsed;

            return true;
        }
    }

    (void)Step;

    return false;
}

static void
UiBeginTooltip(ui_context* Ui)
{
    ui_float* F = UiFloatPush(Ui);
    F->Pos = float2{Ui->Mouse.x + 16.0f, Ui->Mouse.y + 20.0f};
    F->Size = float2{};
    F->AutoSize = true;
    F->Tooltip = true;
    F->Layer = 3;
    F->Order = 0x7FFFFFFF;
    F->TitleHeight = 0.0f;

    UiFloatBegin(Ui, F);
}

static void
UiEndTooltip(ui_context* Ui)
{
    DASSERT(Ui->FloatDepth > 0, "ui tooltip stack underflow");

    UiFloatEnd(Ui, &Ui->Floats[Ui->FloatDepth - 1]);
}

static void
UiSetTooltip(ui_context* Ui, const char* Text)
{
    snprintf(Ui->TooltipText, sizeof(Ui->TooltipText), "%s", Text);
    Ui->TooltipPending = true;
}

static bool
UiBeginItemTooltip(ui_context* Ui)
{
    if (!UiIsItemHovered(Ui))
        return false;

    UiBeginTooltip(Ui);

    return true;
}

static bool
UiBeginListBox(ui_context* Ui, const char* Label, float2 Size)
{
    if (Size.x <= 0.0f)
        Size.x = UiCalcItemWidth(Ui);

    if (Size.y <= 0.0f)
        Size.y = UiGetFrameHeight(Ui) * 7.0f;

    UiItemSize(Ui, Size);

    ui_rect R = UiItemRect(Ui);

    UiPushIdStr(Ui, Label);
    UiRectRounded(Ui, R, Ui->Style.Frame, Ui->Style.FrameRounding);
    UiRectStroked(Ui, R, Ui->Style.Border, Ui->Style.FrameRounding, Ui->Style.FrameBorderSize);
    UiBeginScroll(Ui, "##list", R, 0.0f);

    return true;
}

static void
UiEndListBox(ui_context* Ui)
{
    UiEndScroll(Ui);
    UiPopId(Ui);
}

static bool
UiListBox(ui_context* Ui, const char* Label, int* Current, const char* const* Items, int Count, int HeightItems)
{
    float2 Size{0.0f, HeightItems > 0 ? UiGetFrameHeight(Ui) * (float)HeightItems : 0.0f};
    bool Changed = false;

    if (UiBeginListBox(Ui, Label, Size)) {
        for (int i = 0; i < Count; ++i) {
            if (UiSelectable(Ui, Items[i], i == *Current, UiSelectable_None)) {
                *Current = i;
                Changed = true;
            }

            if (i == *Current)
                UiSetItemDefaultFocus(Ui);
        }

        UiEndListBox(Ui);
    }

    return Changed;
}

static bool
UiTreeNodeEx(ui_context* Ui, const char* Label, bool DefaultOpen)
{
    uint32_t Id = UiGetId(Ui, Label);
    ui_value_state* State = UiFindValue(Ui, Id);
    if (State->Fresh && DefaultOpen)
        State->Value = 1;

    if (Ui->NextItemOpenSet) {
        State->Value = Ui->NextItemOpen ? 1 : 0;
        Ui->NextItemOpenSet = false;
    }

    bool Open = State->Value != 0;
    float2 Text = UiCalcTextSize(Ui, Label, 1.0f);
    float Width = Ui->Layout.ContentMax.x - Ui->Layout.ContentMin.x;
    float RowHeight = MAX(UiGetTextLineHeight(Ui), Ui->Style.FrameHeight * 0.75f);

    UiItemSize(Ui, float2{Width, RowHeight});

    ui_rect R = UiItemRect(Ui);
    bool Hot = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, 0);
    if (Clicked) {
        State->Value = Open ? 0 : 1;
        Open = State->Value != 0;
    }

    if (Hot)
        UiRect(Ui, R, Ui->Style.HeaderHot);

    float TextY = R.Y + (R.H - Text.y) * 0.5f;

    UiText(Ui, R.X + 4.0f, TextY, 1.0f, Ui->Style.TextDisabled, Open ? "v" : ">");
    UiText(Ui, R.X + 16.0f, TextY, 1.0f, Ui->Style.Text, Label);
    UiDrawFocusRing(Ui, R);

    if (Open) {
        UiIndent(Ui, Ui->Style.Indent);
        UiPushIdStr(Ui, Label);
    }

    DASSERT(Ui->TreeDepth < UI_MAX_TREE_DEPTH, "ui tree stack overflow");

    Ui->TreeStack[Ui->TreeDepth++].Open = Open;

    return Open;
}

static bool
UiTreeNode(ui_context* Ui, const char* Label)
{
    return UiTreeNodeEx(Ui, Label, false);
}

static void
UiTreePop(ui_context* Ui)
{
    if (Ui->TreeDepth <= 0)
        return;

    bool Open = Ui->TreeStack[--Ui->TreeDepth].Open;
    if (Open) {
        UiUnindent(Ui, Ui->Style.Indent);
        UiPopId(Ui);
    }
}

static bool
UiColorButton(ui_context* Ui, const char* Label, const float* Color, float2 Size)
{
    if (Size.x <= 0.0f)
        Size.x = Ui->Style.FrameHeight;

    if (Size.y <= 0.0f)
        Size.y = Ui->Style.FrameHeight;

    UiItemSize(Ui, Size);

    ui_rect R = UiItemRect(Ui);
    uint32_t Id = UiGetId(Ui, Label);
    bool Hot = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, 0);
    float Rounding = Ui->Style.FrameRounding;

    if (Color[3] < 1.0f)
        UiDrawCheckerboard(Ui, R, 8.0f);

    UiRectRounded(Ui, R, UiColorF(Color[0], Color[1], Color[2], Color[3]), Rounding);
    UiRectStroked(Ui, R, Hot ? Ui->Style.NavHighlight : Ui->Style.Border, Rounding, Ui->Style.FrameBorderSize);
    UiDrawFocusRing(Ui, R);

    return Clicked;
}

static bool
UiColorPicker4(ui_context* Ui, const char* Label, float* Color, bool Alpha)
{
    UiPushIdStr(Ui, Label);

    bool Changed = false;
    float3 Hsv = RgbToHsv(Color[0], Color[1], Color[2]);
    float Square = 160.0f;
    float BarHeight = 16.0f;

    UiItemSize(Ui, float2{Square, Square});

    ui_rect SR = UiItemRect(Ui);
    uint32_t SvId = UiGetId(Ui, "sv");
    bool Hot = false;
    bool Held = false;
    UiButtonBehavior(Ui, SvId, SR, &Hot, &Held);

    if (Held) {
        Hsv.y = CLAMP((Ui->Mouse.x - SR.X) / SR.W, 0.0f, 1.0f);
        Hsv.z = 1.0f - CLAMP((Ui->Mouse.y - SR.Y) / SR.H, 0.0f, 1.0f);
        Changed = true;
    }

    float3 Pure = HsvToRgb(Hsv.x, 1.0f, 1.0f);
    uint32_t White = UiColor(255, 255, 255, 255);

    UiRectGradient(Ui, SR, White, UiColorF(Pure.x, Pure.y, Pure.z, 1.0f), UiColor(0, 0, 0, 255), UiColor(0, 0, 0, 255));
    UiRectStroked(Ui, SR, Ui->Style.Border, 0.0f, 1.0f);
    UiCircle(Ui, float2{SR.X + SR.W * Hsv.y, SR.Y + SR.H * (1.0f - Hsv.z)}, 4.0f, UiColor(255, 255, 255, 255));
    UiCircle(Ui, float2{SR.X + SR.W * Hsv.y, SR.Y + SR.H * (1.0f - Hsv.z)}, 4.0f, UiColor(0, 0, 0, 255));

    UiNewLine(Ui);
    UiItemSize(Ui, float2{Square, BarHeight});

    ui_rect HR = UiItemRect(Ui);
    uint32_t HueId = UiGetId(Ui, "hue");
    Hot = false;
    Held = false;
    UiButtonBehavior(Ui, HueId, HR, &Hot, &Held);

    if (Held) {
        Hsv.x = CLAMP((Ui->Mouse.x - HR.X) / HR.W, 0.0f, 1.0f);
        Changed = true;
    }

    for (int32_t i = 0; i < 24; ++i) {
        float T0 = (float)i / 24.0f;
        float T1 = (float)(i + 1) / 24.0f;
        float3 C = HsvToRgb(T0, 1.0f, 1.0f);

        UiRect(Ui, ui_rect{HR.X + HR.W * T0, HR.Y, HR.W * (T1 - T0) + 1.0f, HR.H}, UiColorF(C.x, C.y, C.z, 1.0f));
    }

    UiRectStroked(Ui, HR, Ui->Style.Border, 0.0f, 1.0f);
    UiRect(Ui, ui_rect{HR.X + HR.W * Hsv.x - 1.0f, HR.Y - 1.0f, 2.0f, HR.H + 2.0f}, White);

    if (Changed)
        Hsv.x = CLAMP(Hsv.x, 0.0f, 1.0f);

    float3 Rgb = HsvToRgb(Hsv.x, Hsv.y, Hsv.z);

    if (Changed) {
        Color[0] = Rgb.x;
        Color[1] = Rgb.y;
        Color[2] = Rgb.z;
    }

    UiNewLine(Ui);

    if (Alpha) {
        UiItemSize(Ui, float2{Square, BarHeight});

        ui_rect AR = UiItemRect(Ui);
        uint32_t AlphaId = UiGetId(Ui, "alpha");
        Hot = false;
        Held = false;
        UiButtonBehavior(Ui, AlphaId, AR, &Hot, &Held);

        if (Held)
            Color[3] = CLAMP((Ui->Mouse.x - AR.X) / AR.W, 0.0f, 1.0f);

        UiDrawCheckerboard(Ui, AR, 8.0f);
        UiRectGradient(
            Ui, AR,
            UiColor((uint32_t)(Color[0] * 255.0f), (uint32_t)(Color[1] * 255.0f), (uint32_t)(Color[2] * 255.0f), 0),
            UiColor((uint32_t)(Color[0] * 255.0f), (uint32_t)(Color[1] * 255.0f), (uint32_t)(Color[2] * 255.0f), 255),
            UiColor((uint32_t)(Color[0] * 255.0f), (uint32_t)(Color[1] * 255.0f), (uint32_t)(Color[2] * 255.0f), 255),
            UiColor((uint32_t)(Color[0] * 255.0f), (uint32_t)(Color[1] * 255.0f), (uint32_t)(Color[2] * 255.0f), 0));

        UiRectStroked(Ui, AR, Ui->Style.Border, 0.0f, 1.0f);
        UiRect(Ui, ui_rect{AR.X + AR.W * Color[3] - 1.0f, AR.Y - 1.0f, 2.0f, AR.H + 2.0f}, White);
        UiNewLine(Ui);
    }

    UiPushItemWidth(Ui, Square);
    Changed |= UiDragFloat(Ui, "R", &Color[0], 0.005f, 0.0f, 1.0f, "%.2f");
    Changed |= UiDragFloat(Ui, "G", &Color[1], 0.005f, 0.0f, 1.0f, "%.2f");
    Changed |= UiDragFloat(Ui, "B", &Color[2], 0.005f, 0.0f, 1.0f, "%.2f");

    if (Alpha)
        Changed |= UiDragFloat(Ui, "A", &Color[3], 0.005f, 0.0f, 1.0f, "%.2f");

    UiPopItemWidth(Ui);
    UiPopId(Ui);

    return Changed;
}

static bool
UiColorPicker3(ui_context* Ui, const char* Label, float* Color)
{
    return UiColorPicker4(Ui, Label, Color, false);
}

static bool
UiColorEdit4(ui_context* Ui, const char* Label, float* Color, bool Alpha)
{
    float2 Size{Ui->Style.FrameHeight, Ui->Style.FrameHeight};
    bool Clicked = UiColorButton(Ui, Label, Color, Size);
    ui_rect BR = UiItemRect(Ui);

    if (Label[0] && Label[0] != '#' && Label[0] != '\0') {
        UiSameLine(Ui, 0.0f, -1.0f);
        UiTextLine(Ui, 1.0f, Ui->Style.Text, Label);
    }

    if (Clicked) {
        Ui->NextPopupPos = float2{BR.X, BR.Y + BR.H};
        Ui->NextPopupPosSet = true;
        UiOpenPopup(Ui, Label);
    }

    bool Changed = false;

    if (UiBeginPopup(Ui, Label, UiPopup_None)) {
        Changed = UiColorPicker4(Ui, "##picker", Color, Alpha);
        UiEndPopup(Ui);
    }

    return Changed;
}

static bool
UiColorEdit3(ui_context* Ui, const char* Label, float* Color)
{
    return UiColorEdit4(Ui, Label, Color, false);
}

static void
UiPlotGrid(ui_context* Ui, ui_rect R, float Min, float Max)
{
    for (int32_t i = 1; i < 4; ++i) {
        float T = (float)i / 4.0f;
        UiRect(Ui, ui_rect{R.X, R.Y + R.H * T, R.W, 1.0f}, Ui->Style.Separator);
        UiRect(Ui, ui_rect{R.X + R.W * T, R.Y, 1.0f, R.H}, Ui->Style.Separator);
    }

    (void)Min;
    (void)Max;
}

static void
UiPlotScale(const float* Values, int Count, float* Min, float* Max)
{
    if (*Min == *Max) {
        float Lo = 1.0e18f;
        float Hi = -1.0e18f;

        for (int i = 0; i < Count; ++i) {
            Lo = MIN(Lo, Values[i]);
            Hi = MAX(Hi, Values[i]);
        }

        if (Lo == Hi) {
            Lo -= 1.0f;
            Hi += 1.0f;
        }

        *Min = Lo;
        *Max = Hi;
    }
}

static bool
UiPlotLines(ui_context* Ui, const char* Label, const float* Values, int Count, int Offset, const char* Overlay,
            float Min, float Max, float2 Size)
{
    if (Size.x <= 0.0f)
        Size.x = UiCalcItemWidth(Ui);

    if (Size.y <= 0.0f)
        Size.y = UiGetFrameHeight(Ui) * 3.0f;

    UiItemSize(Ui, Size);

    ui_rect R = UiItemRect(Ui);
    float Pad = 4.0f;
    int N = MAX(Count - Offset, 0);

    UiPlotScale(Values + Offset, N, &Min, &Max);

    float Range = Max - Min;
    if (Range <= 0.0f)
        Range = 1.0f;

    UiRectRounded(Ui, R, Ui->Style.Frame, Ui->Style.FrameRounding);
    UiPlotGrid(Ui, ui_rect{R.X + Pad, R.Y + Pad, R.W - Pad * 2.0f, R.H - Pad * 2.0f}, Min, Max);

    float Inner = R.H - Pad * 2.0f;
    float Step = R.W / (float)MAX(N - 1, 1);

    for (int i = 0; i + 1 < N; ++i) {
        float V0 = Values[Offset + i];
        float V1 = Values[Offset + i + 1];
        float Y0 = R.Y + Pad + (1.0f - (V0 - Min) / Range) * Inner;
        float Y1 = R.Y + Pad + (1.0f - (V1 - Min) / Range) * Inner;
        float Top = MIN(Y0, Y1);

        UiRect(Ui, ui_rect{R.X + Step * (float)i, Top, Step + 1.0f, AbsF32(Y1 - Y0) + 1.0f}, Ui->Style.SliderGrab);
    }

    UiRectStroked(Ui, R, Ui->Style.Border, Ui->Style.FrameRounding, Ui->Style.FrameBorderSize);

    if (Overlay)
        UiText(Ui, R.X + 4.0f, R.Y + 2.0f, 1.0f, Ui->Style.Text, Overlay);

    return UiIsItemHovered(Ui);
}

static bool
UiPlotHistogram(ui_context* Ui, const char* Label, const float* Values, int Count, int Offset, const char* Overlay,
                float Min, float Max, float2 Size)
{
    if (Size.x <= 0.0f)
        Size.x = UiCalcItemWidth(Ui);

    if (Size.y <= 0.0f)
        Size.y = UiGetFrameHeight(Ui) * 3.0f;

    UiItemSize(Ui, Size);

    ui_rect R = UiItemRect(Ui);
    float Pad = 4.0f;
    int N = MAX(Count - Offset, 0);

    UiPlotScale(Values + Offset, N, &Min, &Max);

    float Range = Max - Min;
    if (Range <= 0.0f)
        Range = 1.0f;

    UiRectRounded(Ui, R, Ui->Style.Frame, Ui->Style.FrameRounding);
    UiPlotGrid(Ui, ui_rect{R.X + Pad, R.Y + Pad, R.W - Pad * 2.0f, R.H - Pad * 2.0f}, Min, Max);

    float Inner = R.H - Pad * 2.0f;
    float Step = R.W / (float)MAX(N, 1);

    for (int i = 0; i < N; ++i) {
        float T = (Values[Offset + i] - Min) / Range;
        float H = CLAMP(T, 0.0f, 1.0f) * Inner;

        UiRect(Ui, ui_rect{R.X + Step * (float)i, R.Y + Pad + Inner - H, MAX(1.0f, Step - 1.0f), H},
               Ui->Style.SliderGrab);
    }

    UiRectStroked(Ui, R, Ui->Style.Border, Ui->Style.FrameRounding, Ui->Style.FrameBorderSize);

    if (Overlay)
        UiText(Ui, R.X + 4.0f, R.Y + 2.0f, 1.0f, Ui->Style.Text, Overlay);

    return UiIsItemHovered(Ui);
}

static void
UiBeginColumns(ui_context* Ui, const char* Name, int Count, bool Border)
{
    if (Count < 1)
        Count = 1;

    if (Count > UI_MAX_COLUMNS)
        Count = UI_MAX_COLUMNS;

    DASSERT(Ui->ColumnsDepth < UI_MAX_COLUMNS, "ui columns stack overflow");

    UiPushIdStr(Ui, Name);

    ui_columns_state* S = &Ui->Columns[Ui->ColumnsDepth++];
    S->Count = Count;
    S->Current = 0;
    S->StartX = Ui->Layout.ContentMin.x;
    S->StartY = Ui->Cursor.y;
    S->Width = (Ui->Layout.ContentMax.x - Ui->Layout.ContentMin.x) / (float)Count;
    S->MaxY = S->StartY;
    S->Border = Border;
    S->SavedContentMinX = Ui->Layout.ContentMin.x;
    S->SavedContentMaxX = Ui->Layout.ContentMax.x;
    S->SavedLineStartX = Ui->Layout.LineStartX;

    Ui->Layout.ContentMin.x = S->StartX;
    Ui->Layout.ContentMax.x = S->StartX + S->Width;
    Ui->Layout.LineStartX = S->StartX;
    Ui->Cursor.x = S->StartX;
}

static void
UiColumns(ui_context* Ui, const char* Name, int Count, bool Border)
{
    UiBeginColumns(Ui, Name, Count, Border);
}

static void
UiNextColumn(ui_context* Ui)
{
    DASSERT(Ui->ColumnsDepth > 0, "ui columns not active");

    ui_columns_state* S = &Ui->Columns[Ui->ColumnsDepth - 1];

    S->MaxY = MAX(S->MaxY, Ui->Cursor.y);
    S->Current++;
    Ui->Layout.ContentMin.x = S->StartX + S->Width * (float)S->Current;
    Ui->Layout.ContentMax.x = Ui->Layout.ContentMin.x + S->Width;
    Ui->Layout.LineStartX = Ui->Layout.ContentMin.x;
    Ui->Cursor.x = Ui->Layout.ContentMin.x;
    Ui->Cursor.y = S->StartY;
    Ui->Layout.LineTop = S->StartY;
    Ui->Layout.LineHeight = 0.0f;
    Ui->Layout.SameLinePending = false;
}

static void
UiEndColumns(ui_context* Ui)
{
    DASSERT(Ui->ColumnsDepth > 0, "ui columns not active");

    ui_columns_state* S = &Ui->Columns[--Ui->ColumnsDepth];

    S->MaxY = MAX(S->MaxY, Ui->Cursor.y);

    if (S->Border) {
        for (int i = 1; i < S->Count; ++i) {
            float X = S->StartX + S->Width * (float)i;

            UiRect(Ui, ui_rect{X, S->StartY, 1.0f, MAX(0.0f, S->MaxY - S->StartY)}, Ui->Style.Separator);
        }
    }

    Ui->Layout.ContentMin.x = S->SavedContentMinX;
    Ui->Layout.ContentMax.x = S->SavedContentMaxX;
    Ui->Layout.LineStartX = S->SavedLineStartX;
    Ui->Cursor.x = Ui->Layout.LineStartX;
    Ui->Cursor.y = S->MaxY + Ui->Style.ItemSpacing;
    Ui->Layout.LineTop = Ui->Cursor.y;
    Ui->Layout.LineHeight = 0.0f;
    UiPopId(Ui);
}

static bool
UiBeginTable(ui_context* Ui, const char* Name, int Columns, bool Borders, float2 Size)
{
    if (Columns < 1)
        Columns = 1;

    if (Columns > UI_MAX_TABLE_COLUMNS)
        Columns = UI_MAX_TABLE_COLUMNS;

    DASSERT(Ui->TableDepth < UI_MAX_TABLE, "ui table stack overflow");

    uint32_t Id = UiGetId(Ui, Name);
    ui_table_state* T = UiFindTable(Ui, Id);

    T->Columns = Columns;
    T->CurrentColumn = -1;
    T->Row = -1;
    T->Borders = Borders;
    T->BorderH = Borders;
    T->BorderV = Borders;
    T->RowBg = Borders;
    T->HeaderRow = false;
    T->StartX = Ui->Cursor.x;
    T->StartY = Ui->Cursor.y;
    T->Width = Size.x > 0.0f ? Size.x : (Ui->Layout.ContentMax.x - Ui->Cursor.x);

    float Fixed = 0.0f;
    float Weight = 0.0f;

    for (int i = 0; i < Columns; ++i) {
        if (T->SetupW[i] > 0.0f)
            Fixed += T->SetupW[i];
        else
            Weight += 1.0f;
    }

    float Remain = MAX(0.0f, T->Width - Fixed);
    float X = T->StartX;

    for (int i = 0; i < Columns; ++i) {
        T->ColumnW[i] =
            T->SetupW[i] > 0.0f ? T->SetupW[i] : (Weight > 0.0f ? Remain / Weight : T->Width / (float)Columns);

        T->ColumnX[i] = X;
        X += T->ColumnW[i];
    }

    T->RowHeight = UiGetFrameHeight(Ui) + Ui->Style.FramePaddingY * 2.0f;
    T->RowY = T->StartY - T->RowHeight - Ui->Style.ItemSpacing;
    T->SetupCount = 0;

    UiPushIdStr(Ui, Name);

    Ui->TableSave[Ui->TableDepth] = Ui->CurrentTable;
    Ui->CurrentTable = T;
    Ui->TableDepth++;

    return true;
}

static void
UiTableSetupColumn(ui_context* Ui, float Width)
{
    DASSERT(Ui->TableDepth > 0, "ui table not active");

    ui_table_state* T = Ui->CurrentTable;
    if (T->SetupCount < UI_MAX_TABLE_COLUMNS)
        T->SetupW[T->SetupCount++] = Width;
}

static void
UiTableNextRow(ui_context* Ui, float MinHeight)
{
    DASSERT(Ui->TableDepth > 0, "ui table not active");

    ui_table_state* T = Ui->CurrentTable;
    if (T->Row >= 0 && T->BorderH) {
        float Y = T->RowY + T->RowHeight + Ui->Style.ItemSpacing * 0.5f;

        UiRect(Ui, ui_rect{T->StartX, Y, T->Width, 1.0f}, Ui->Style.Separator);
    }

    T->RowY += T->RowHeight + Ui->Style.ItemSpacing;
    T->Row++;
    T->CurrentColumn = -1;
    T->RowHeight = MAX(MinHeight, UiGetFrameHeight(Ui) + Ui->Style.FramePaddingY * 2.0f);
    T->HeaderRow = (T->Row == 0);
}

static bool
UiTableNextColumn(ui_context* Ui)
{
    DASSERT(Ui->TableDepth > 0, "ui table not active");

    ui_table_state* T = Ui->CurrentTable;

    T->CurrentColumn++;

    if (T->CurrentColumn >= T->Columns)
        return false;

    Ui->Cursor.x = T->ColumnX[T->CurrentColumn] + Ui->Style.FramePaddingX * 0.5f;
    Ui->Cursor.y = T->RowY;
    Ui->Layout.LineTop = T->RowY;
    Ui->Layout.LineHeight = 0.0f;
    Ui->Layout.SameLinePending = false;
    Ui->NextItemWidth = T->ColumnW[T->CurrentColumn] - Ui->Style.FramePaddingX;

    return true;
}

static bool
UiTableSetColumnIndex(ui_context* Ui, int Index)
{
    ui_table_state* T = Ui->CurrentTable;

    T->CurrentColumn = Index - 1;

    return UiTableNextColumn(Ui);
}

static int
UiTableGetColumnIndex(ui_context* Ui)
{
    return Ui->CurrentTable ? Ui->CurrentTable->CurrentColumn : 0;
}

static void
UiEndTable(ui_context* Ui)
{
    DASSERT(Ui->TableDepth > 0, "ui table not active");

    ui_table_state* T = Ui->CurrentTable;
    float Bottom = T->RowY + T->RowHeight;
    float Height = MAX(0.0f, Bottom - T->StartY);

    if (T->Borders) {
        for (int i = 1; i < T->Columns; ++i)
            UiRect(Ui, ui_rect{T->ColumnX[i], T->StartY, 1.0f, Height}, Ui->Style.Separator);

        UiRectStroked(Ui, ui_rect{T->StartX, T->StartY, T->Width, Height}, Ui->Style.Border, 0.0f, 1.0f);
    }

    Ui->TableDepth--;
    Ui->CurrentTable = Ui->TableSave[Ui->TableDepth];
    UiPopId(Ui);

    Ui->Cursor.x = Ui->Layout.LineStartX;
    Ui->Cursor.y = Bottom + Ui->Style.ItemSpacing;
    Ui->Layout.LineTop = Ui->Cursor.y;
    Ui->Layout.LineHeight = 0.0f;
}

static void
UiTooltip(ui_context* Ui, const char* Text)
{
    snprintf(Ui->TooltipText, sizeof(Ui->TooltipText), "%s", Text);
    Ui->TooltipPending = true;
}

static void
UiDrawTooltip(ui_context* Ui)
{
    if (!Ui->TooltipPending)
        return;

    Ui->TooltipPending = false;

    ui_rect Screen = UiScreenRect(Ui);
    float2 Text = UiCalcTextSize(Ui, Ui->TooltipText, 1.0f);
    float PadX = 8.0f;
    float PadY = 4.0f;
    ui_rect R{Ui->Mouse.x + 12.0f, Ui->Mouse.y + 16.0f, Text.x + PadX * 2.0f, Text.y + PadY * 2.0f};

    if (R.X + R.W > Screen.X + Screen.W)
        R.X = Ui->Mouse.x - 12.0f - R.W;

    if (R.Y + R.H > Screen.Y + Screen.H)
        R.Y = Ui->Mouse.y - 16.0f - R.H;

    if (R.X < Screen.X)
        R.X = Screen.X;

    if (R.Y < Screen.Y)
        R.Y = Screen.Y;

    UiPushClipRect(Ui, Screen);
    UiRectRounded(Ui, R, Ui->Style.Tooltip, Ui->Style.FrameRounding);
    UiRectStroked(Ui, R, Ui->Style.TooltipBorder, Ui->Style.FrameRounding, Ui->Style.TooltipBorderSize);
    UiText(Ui, R.X + PadX, R.Y + PadY, 1.0f, Ui->Style.Text, Ui->TooltipText);
    UiPopClipRect(Ui);
}
