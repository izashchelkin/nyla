static void
WindowsText(frontend* App, uint32_t Codepoint, bool Alt)
{
    if (Codepoint >= 0xd800 && Codepoint <= 0xdbff) {
        App->NativeInput.Surrogate = (uint16_t)Codepoint;
        return;
    }

    uint8_t Bytes[9];
    uint32_t Size = 0;
    if (Alt)
        Bytes[Size++] = 27;

    if (Codepoint >= 0xdc00 && Codepoint <= 0xdfff) {
        Codepoint = App->NativeInput.Surrogate ? 0x10000 + ((App->NativeInput.Surrogate - 0xd800) << 10) + Codepoint - 0xdc00 : 0xfffd;
    } else if (App->NativeInput.Surrogate) {
        Size += Utf8(0xfffd, Bytes + Size);
    }

    App->NativeInput.Surrogate = 0;
    if (Codepoint > 0x10ffff)
        Codepoint = 0xfffd;

    Size += Utf8(Codepoint, Bytes + Size);
    Send(App, byteview{Bytes, Size}, true);
}

static void
WindowsMouse(frontend* App, window_event* E)
{
    MSG* Native = (MSG*)E->Native;
    if (E->Type == WindowEvent_MouseWheel && Native) {
        int32_t Delta = GET_WHEEL_DELTA_WPARAM(Native->wParam);
        if ((Delta > 0 && App->NativeInput.Wheel < 0) || (Delta < 0 && App->NativeInput.Wheel > 0))
            App->NativeInput.Wheel = 0;

        App->NativeInput.Wheel += Delta;
        E->Mouse.Wheel = App->NativeInput.Wheel / WHEEL_DELTA;
        App->NativeInput.Wheel %= WHEEL_DELTA;
        if (!E->Mouse.Wheel)
            return;
    }

    UINT Lines = 3;
    if (E->Type == WindowEvent_MouseWheel)
        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &Lines, 0);

    uint32_t ScrollLines = Lines == WHEEL_PAGESCROLL ? MaxU32(1u, (uint32_t)App->Screen.Rows - 1) : Lines;
    HandleMouse(App, E, ScrollLines);
}
