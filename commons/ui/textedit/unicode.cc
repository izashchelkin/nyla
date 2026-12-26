static uint32_t
Utf8Write(uint32_t Cp, uint8_t* Out)
{
    if (Cp < 0x80) {
        Out[0] = Cp;
        return 1;
    }

    if (Cp < 0x800) {
        Out[0] = 0xc0 | (Cp >> 6);
        Out[1] = 0x80 | (Cp & 63);
        return 2;
    }

    if (Cp < 0x10000) {
        Out[0] = 0xe0 | (Cp >> 12);
        Out[1] = 0x80 | ((Cp >> 6) & 63);
        Out[2] = 0x80 | (Cp & 63);
        return 3;
    }

    Out[0] = 0xf0 | (Cp >> 18);
    Out[1] = 0x80 | ((Cp >> 12) & 63);
    Out[2] = 0x80 | ((Cp >> 6) & 63);
    Out[3] = 0x80 | (Cp & 63);
    return 4;
}

static uint32_t
Utf8Read(uint8_t** Text)
{
    uint32_t Cp = *(*Text)++;
    if (Cp >= 0x80 && (Cp < 0xc2 || Cp > 0xf4))
        return 0xfffd;

    uint32_t Count = Cp < 0x80 ? 0 : Cp < 0xe0 ? 1 : Cp < 0xf0 ? 2 : 3;
    uint32_t Minimum = Count == 1 ? 0x80 : Count == 2 ? 0x800 : Count == 3 ? 0x10000 : 0;
    if (Count)
        Cp &= (1u << (6 - Count)) - 1;

    for (uint32_t i = 0; i < Count; ++i) {
        uint8_t Byte = **Text;
        if ((Byte & 0xc0) != 0x80)
            return 0xfffd;

        Cp = (Cp << 6) | (Byte & 63);
        ++*Text;
    }

    return Cp < Minimum || Cp > 0x10ffff || (Cp >= 0xd800 && Cp <= 0xdfff) ? 0xfffd : Cp;
}
