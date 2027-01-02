struct native_input
{
    xkb_compose_table* ComposeTable;
    xkb_compose_state* Compose;
};

static native_input* NativeInput;

static void
EditorInitInput()
{
    NativeInput = PUSH_ALLOC(&PermanentAlloc, native_input, 1);
    NativeInput->ComposeTable =
        xkb_compose_table_new_from_locale(WinGetXkbContext(), "C.UTF-8", XKB_COMPOSE_COMPILE_NO_FLAGS);
    if (NativeInput->ComposeTable)
        NativeInput->Compose = xkb_compose_state_new(NativeInput->ComposeTable, XKB_COMPOSE_STATE_NO_FLAGS);
}

static void
EditorNativeKey(window_event* E)
{
    (void)E;
}

static uint32_t
EditorKeyCodepoint(window_event* E)
{
    return xkb_keysym_to_utf32(xkb_state_key_get_one_sym(WinGetXkbState(), E->Keycode));
}

static int
EditorKeyText(window_event* E, char* Text, uint32_t Capacity)
{
    native_input* P = NativeInput;
    if (P->Compose) {
        xkb_compose_state_feed(P->Compose, xkb_state_key_get_one_sym(WinGetXkbState(), E->Keycode));

        xkb_compose_status Status = xkb_compose_state_get_status(P->Compose);
        if (Status == XKB_COMPOSE_COMPOSING)
            return 0;

        if (Status == XKB_COMPOSE_COMPOSED) {
            int Count = xkb_compose_state_get_utf8(P->Compose, Text, Capacity);
            xkb_compose_state_reset(P->Compose);
            return Count;
        }

        if (Status == XKB_COMPOSE_CANCELLED) {
            xkb_compose_state_reset(P->Compose);
            return 0;
        }
    }

    return xkb_state_key_get_utf8(WinGetXkbState(), E->Keycode, Text, Capacity);
}
