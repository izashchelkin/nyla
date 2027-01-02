static const char*
XkbKeyName(key Key)
{
    switch (Key) {
    case Key_Escape: {
        return "ESC";
    } break;

    case Key_Grave: {
        return "TLDE";
    } break;

    case Key_1: {
        return "AE01";
    } break;

    case Key_2: {
        return "AE02";
    } break;

    case Key_3: {
        return "AE03";
    } break;

    case Key_4: {
        return "AE04";
    } break;

    case Key_5: {
        return "AE05";
    } break;

    case Key_6: {
        return "AE06";
    } break;

    case Key_7: {
        return "AE07";
    } break;

    case Key_8: {
        return "AE08";
    } break;

    case Key_9: {
        return "AE09";
    } break;

    case Key_0: {
        return "AE10";
    } break;

    case Key_Minus: {
        return "AE11";
    } break;

    case Key_Equal: {
        return "AE12";
    } break;

    case Key_Backspace: {
        return "BKSP";
    } break;

    case Key_Tab: {
        return "TAB";
    } break;

    case Key_Q: {
        return "AD01";
    } break;

    case Key_W: {
        return "AD02";
    } break;

    case Key_E: {
        return "AD03";
    } break;

    case Key_R: {
        return "AD04";
    } break;

    case Key_T: {
        return "AD05";
    } break;

    case Key_Y: {
        return "AD06";
    } break;

    case Key_U: {
        return "AD07";
    } break;

    case Key_I: {
        return "AD08";
    } break;

    case Key_O: {
        return "AD09";
    } break;

    case Key_P: {
        return "AD10";
    } break;

    case Key_LeftBracket: {
        return "AD11";
    } break;

    case Key_RightBracket: {
        return "AD12";
    } break;

    case Key_Enter: {
        return "RTRN";
    } break;

    case Key_CapsLock: {
        return "CAPS";
    } break;

    case Key_A: {
        return "AC01";
    } break;

    case Key_S: {
        return "AC02";
    } break;

    case Key_D: {
        return "AC03";
    } break;

    case Key_F: {
        return "AC04";
    } break;

    case Key_G: {
        return "AC05";
    } break;

    case Key_H: {
        return "AC06";
    } break;

    case Key_J: {
        return "AC07";
    } break;

    case Key_K: {
        return "AC08";
    } break;

    case Key_L: {
        return "AC09";
    } break;

    case Key_Semicolon: {
        return "AC10";
    } break;

    case Key_Apostrophe: {
        return "AC11";
    } break;

    case Key_LeftShift: {
        return "LFSH";
    } break;

    case Key_Z: {
        return "AB01";
    } break;

    case Key_X: {
        return "AB02";
    } break;

    case Key_C: {
        return "AB03";
    } break;

    case Key_V: {
        return "AB04";
    } break;

    case Key_B: {
        return "AB05";
    } break;

    case Key_N: {
        return "AB06";
    } break;

    case Key_M: {
        return "AB07";
    } break;

    case Key_Comma: {
        return "AB08";
    } break;

    case Key_Period: {
        return "AB09";
    } break;

    case Key_Slash: {
        return "AB10";
    } break;

    case Key_RightShift: {
        return "RTSH";
    } break;

    case Key_LeftCtrl: {
        return "LCTL";
    } break;

    case Key_LeftAlt: {
        return "LALT";
    } break;

    case Key_Space: {
        return "SPCE";
    } break;

    case Key_RightAlt: {
        return "RALT";
    } break;

    case Key_RightCtrl: {
        return "RCTL";
    } break;

    case Key_ArrowLeft: {
        return "LEFT";
    } break;

    case Key_ArrowRight: {
        return "RGHT";
    } break;

    case Key_ArrowUp: {
        return "UP";
    } break;

    case Key_ArrowDown: {
        return "DOWN";
    } break;

    case Key_Home: {
        return "HOME";
    } break;

    case Key_End: {
        return "END";
    } break;

    case Key_PageUp: {
        return "PGUP";
    } break;

    case Key_PageDown: {
        return "PGDN";
    } break;

    case Key_Insert: {
        return "INS";
    } break;

    case Key_Delete: {
        return "DELE";
    } break;

    case Key_F1: {
        return "FK01";
    } break;

    case Key_F2: {
        return "FK02";
    } break;

    case Key_F3: {
        return "FK03";
    } break;

    case Key_F4: {
        return "FK04";
    } break;

    case Key_F5: {
        return "FK05";
    } break;

    case Key_F6: {
        return "FK06";
    } break;

    case Key_F7: {
        return "FK07";
    } break;

    case Key_F8: {
        return "FK08";
    } break;

    case Key_F9: {
        return "FK09";
    } break;

    case Key_F10: {
        return "FK10";
    } break;

    case Key_F11: {
        return "FK11";
    } break;

    case Key_F12: {
        return "FK12";
    } break;

    case Key_Unknown:
    case Key_Count: {
    } break;
    }

    DASSERT(false);

    return nullptr;
}

static key
XkbKeypadKey(xkb_keysym_t Sym)
{
    switch (Sym) {
    case XKB_KEY_KP_Enter: {
        return Key_Enter;
    } break;

    case XKB_KEY_KP_Tab: {
        return Key_Tab;
    } break;

    case XKB_KEY_KP_Home: {
        return Key_Home;
    } break;

    case XKB_KEY_KP_End: {
        return Key_End;
    } break;

    case XKB_KEY_KP_Left: {
        return Key_ArrowLeft;
    } break;

    case XKB_KEY_KP_Right: {
        return Key_ArrowRight;
    } break;

    case XKB_KEY_KP_Up: {
        return Key_ArrowUp;
    } break;

    case XKB_KEY_KP_Down: {
        return Key_ArrowDown;
    } break;

    case XKB_KEY_KP_Prior: {
        return Key_PageUp;
    } break;

    case XKB_KEY_KP_Next: {
        return Key_PageDown;
    } break;

    case XKB_KEY_KP_Insert: {
        return Key_Insert;
    } break;

    case XKB_KEY_KP_Delete: {
        return Key_Delete;
    } break;

    default: {
        return Key_Unknown;
    } break;
    }
}
