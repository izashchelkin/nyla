static void
EditorInitInput()
{
}

static void
EditorNativeKey(window_event* E)
{
    bool AltGr = (E->Modifiers & WindowModifier_Ctrl) && (E->Modifiers & WindowModifier_Alt) &&
                 (GetKeyState(VK_RMENU) & 0x8000);
    if (AltGr)
        E->Modifiers &= ~(uint32_t)(WindowModifier_Ctrl | WindowModifier_Alt);
}

static uint32_t
EditorKeyCodepoint(window_event* E)
{
    MSG* Native = (MSG*)E->Native;
    UINT Code = (UINT)Native->wParam;
    if (Code >= 'A' && Code <= 'Z')
        return Code;

    BYTE Keys[256]{};
    Keys[VK_SHIFT] = E->Modifiers & WindowModifier_Shift ? 0x80 : 0;
    wchar_t Text[8];
    int Count = ToUnicodeEx(Code, (UINT)(Native->lParam >> 16) & 0xff, Keys, Text, COUNT(Text), 4, GetKeyboardLayout(0));

    return Count == 1 ? Text[0] : 0;
}

static int
EditorKeyText(window_event* E, char* Text, uint32_t Capacity)
{
    MSG* Native = (MSG*)E->Native;
    UINT Message = Native->message == WM_SYSKEYDOWN ? WM_SYSCHAR : WM_CHAR;
    wchar_t Wide[16];
    int Count = 0;
    MSG Char{};
    while (Count < (int)COUNT(Wide) && PeekMessageW(&Char, Native->hwnd, Message, Message, PM_REMOVE)) {
        uint32_t Repeats = MAX((uint32_t)LOWORD(Char.lParam), 1u);
        for (uint32_t i = 0; i < Repeats && Count < (int)COUNT(Wide); ++i)
            Wide[Count++] = (wchar_t)Char.wParam;
    }

    return Count ? WideCharToMultiByte(CP_UTF8, 0, Wide, Count, Text, (int)Capacity, nullptr, nullptr) : 0;
}
