static uint32_t
Utf8(uint32_t Cp, uint8_t* Out)
{
    if (Cp < 0x80) {
        Out[0] = (uint8_t)Cp;
        return 1;
    }

    if (Cp < 0x800) {
        Out[0] = (uint8_t)(0xc0 | (Cp >> 6));
        Out[1] = (uint8_t)(0x80 | (Cp & 63));
        return 2;
    }

    if (Cp < 0x10000) {
        Out[0] = (uint8_t)(0xe0 | (Cp >> 12));
        Out[1] = (uint8_t)(0x80 | ((Cp >> 6) & 63));
        Out[2] = (uint8_t)(0x80 | (Cp & 63));
        return 3;
    }

    Out[0] = (uint8_t)(0xf0 | (Cp >> 18));
    Out[1] = (uint8_t)(0x80 | ((Cp >> 12) & 63));
    Out[2] = (uint8_t)(0x80 | ((Cp >> 6) & 63));
    Out[3] = (uint8_t)(0x80 | (Cp & 63));

    return 4;
}

static uint32_t
Utf8Decode(uint8_t* Text, uint64_t Size, uint32_t* Codepoint)
{
    uint8_t Byte = Text[0];
    *Codepoint = Byte;
    if (Byte < 0x80)
        return 1;

    uint32_t Length = Byte >= 0xc2 && Byte <= 0xdf ? 2 : Byte >= 0xe0 && Byte <= 0xef ? 3 : Byte >= 0xf0 && Byte <= 0xf4 ? 4 : 1;
    uint32_t Cp = Byte & (0x7fu >> Length);
    bool Valid = Length > 1 && Length <= Size;
    for (uint32_t i = 1; Valid && i < Length; ++i) {
        Valid = (Text[i] & 0xc0) == 0x80;
        Cp = (Cp << 6) | (Text[i] & 63);
    }

    uint32_t Minimum = Length == 2 ? 0x80 : Length == 3 ? 0x800 : 0x10000;
    if (!Valid || Cp < Minimum || Cp > 0x10ffff || (Cp >= 0xd800 && Cp <= 0xdfff)) {
        *Codepoint = 0xfffd;
        return 1;
    }

    *Codepoint = Cp;

    return Length;
}

static uint32_t
Utf8Read(uint8_t** Text)
{
    uint32_t Codepoint = 0;
    *Text += Utf8Decode(*Text, 4, &Codepoint);

    return Codepoint;
}
