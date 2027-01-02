static bool
TextCell(text_writer* Writer, uint32_t Codepoint, uint32_t Attrs, bool Newline)
{
    uint8_t Bytes[4];
    uint32_t Size = 0;
    if (!(Attrs & (Attr_Continuation | Attr_WrapPadding)))
        Size = Utf8(Codepoint, Bytes);

    if (Size > Writer->Capacity - Writer->Size)
        return false;

    if (Writer->Data)
        memcpy(Writer->Data + Writer->Size, Bytes, Size);

    Writer->Size += Size;

    if (Codepoint != ' ')
        Writer->Trimmed = Writer->Size;

    if (!Newline)
        return true;

    Writer->Size = Writer->Trimmed > Writer->Line ? Writer->Trimmed : Writer->Line;
    if (!Writer->Size)
        return true;

    if (Writer->Size == Writer->Capacity)
        return false;

    if (Writer->Data)
        Writer->Data[Writer->Size] = '\n';

    Writer->Line = ++Writer->Size;

    return true;
}
