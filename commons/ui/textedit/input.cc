#define EDITOR_KEY_BYTES 128

static byteview
EditorKeyBytes(window_event* E, char* Text)
{
    bool Ctrl = E->Modifiers & WindowModifier_Ctrl;
    bool Alt = E->Modifiers & WindowModifier_Alt;
    key Key = E->Key;
    if ((Ctrl && !Alt && Key == Key_Backspace) || (Ctrl && (E->Modifiers & WindowModifier_Shift) && Key == Key_C))
        return byteview{};

    Text[0] = 27;
    Text[1] = Key == Key_Enter ? '\r' : Key == Key_Tab ? '\t' : Key == Key_Backspace ? 127 :
              Key == Key_Delete ? 4 : Key == Key_Escape ? 27 : Key == Key_Home ? 1 :
              Key == Key_End ? 5 : Key == Key_PageDown ? 22 : 0;
    if (Key == Key_PageUp) {
        Text[1] = 'v';
        Alt = true;
    }

    if (Text[1])
        return byteview{(uint8_t*)Text + (Alt ? 0 : 1), Alt ? 2u : 1u};

    if (Key != Key_Unknown && Key != Key_Space && !(Key >= Key_Grave && Key <= Key_Equal) &&
        !(Key >= Key_Q && Key <= Key_RightBracket) && !(Key >= Key_A && Key <= Key_Apostrophe) &&
        !(Key >= Key_Z && Key <= Key_Slash))
        return byteview{};

    int Count = 0;
    if (Ctrl) {
        uint32_t Cp = EditorKeyCodepoint(E);
        if (Cp >= 'a' && Cp <= 'z')
            Cp -= 'a' - 'A';

        if (Cp >= '@' && Cp <= '_') {
            Text[0] = (char)(Cp & 31);
            Count = 1;
        } else if (Cp == ' ' || Cp == '2') {
            Text[0] = 0;
            Count = 1;
        } else if (Cp == '?' || Cp == '8') {
            Text[0] = 127;
            Count = 1;
        } else if (Cp >= '3' && Cp <= '7') {
            Text[0] = (char)(Cp - '3' + 27);
            Count = 1;
        } else if (Cp == '/' || Cp == '-') {
            Text[0] = 31;
            Count = 1;
        }
    } else {
        Count = EditorKeyText(E, Text, EDITOR_KEY_BYTES);
        if (Count && (uint8_t)Text[0] < 32)
            return byteview{};
    }

    if (Count > 0 && Count < (int)EDITOR_KEY_BYTES - 1) {
        if (Alt) {
            memmove(Text + 1, Text, (size_t)Count);
            Text[0] = 27;
            ++Count;
        }

        return byteview{(uint8_t*)Text, (uint32_t)Count};
    }

    return byteview{};
}
