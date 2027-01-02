static bool
BufferSpace(uint32_t Cp)
{
    return Cp == ' ' || Cp == '\t' || Cp == '\n' || Cp == '\r' || Cp == 0xa0 ||
           (Cp >= 0x2000 && Cp <= 0x200a) || Cp == 0x2028 || Cp == 0x2029 || Cp == 0x3000;
}

#if defined(_WIN32)
static bool
BufferLetter(uint32_t Cp)
{
    return Cp < 0x10000 && IsCharAlphaNumericW((wchar_t)Cp);
}

static uint32_t
BufferCase(uint32_t Cp, bool Upper)
{
    if (Cp >= 0x10000)
        return Cp;

    wchar_t Text[]{(wchar_t)Cp};
    if (Upper)
        CharUpperBuffW(Text, 1);
    else
        CharLowerBuffW(Text, 1);

    return Text[0];
}
#else
static locale_t
BufferLocale()
{
    static locale_t Locale;
    if (!Locale) {
#if defined(__APPLE__)
        Locale = newlocale(LC_CTYPE_MASK, "en_US.UTF-8", nullptr);
#else
        Locale = newlocale(LC_CTYPE_MASK, "C.UTF-8", nullptr);
#endif
    }

    return Locale;
}

static bool
BufferLetter(uint32_t Cp)
{
    locale_t Locale = BufferLocale();

    return Locale && iswalnum_l(Cp, Locale);
}

static uint32_t
BufferCase(uint32_t Cp, bool Upper)
{
    locale_t Locale = BufferLocale();
    if (Locale)
        return Upper ? towupper_l(Cp, Locale) : towlower_l(Cp, Locale);

    if (Upper && Cp >= 'a' && Cp <= 'z')
        return Cp - 'a' + 'A';

    return !Upper && Cp >= 'A' && Cp <= 'Z' ? Cp + 'a' - 'A' : Cp;
}
#endif

static bool
BufferWord(uint32_t Cp)
{
    if (Cp < 128)
        return (Cp >= 'a' && Cp <= 'z') || (Cp >= 'A' && Cp <= 'Z') || (Cp >= '0' && Cp <= '9');

    return !CodepointWidth(Cp) || BufferLetter(Cp);
}

static uint32_t
BufferWordEnd(editor_buffer* Buffer, uint32_t At, bool Backward)
{
    if (Backward) {
        while (At && !BufferWord(BufferAt(Buffer, At - 1)))
            --At;

        while (At && BufferWord(BufferAt(Buffer, At - 1)))
            --At;
    } else {
        uint32_t Size = BufferSize(Buffer);
        while (At < Size && !BufferWord(BufferAt(Buffer, At)))
            ++At;

        while (At < Size && BufferWord(BufferAt(Buffer, At)))
            ++At;
    }

    return At;
}

static bool
BufferReplace(editor_buffer* Buffer, uint32_t At, uint32_t Removed, uint32_t* Text, uint32_t Inserted)
{
    uint32_t Size = BufferSize(Buffer);
    DASSERT(At <= Size && Removed <= Size - At);

    if (Inserted > Removed && !BufferReserve(Buffer, Inserted - Removed))
        return false;

    uint32_t* Other = Buffer->SecondaryPoint;
    if (Other && *Other > At)
        *Other = *Other >= At + Removed ? *Other - Removed + Inserted : At;

    BufferSeek(Buffer, At);
    BufferRemove(Buffer, Removed);
    for (uint32_t i = 0; i < Inserted; ++i)
        BufferPut(Buffer, Text[i]);

    if (Buffer->Mark > At)
        Buffer->Mark = Buffer->Mark >= At + Removed ? Buffer->Mark - Removed + Inserted : At;

    Buffer->Vertical = false;
    return true;
}

static bool
BufferEdit(editor_buffer* Buffer, uint32_t At, uint32_t Removed, uint32_t* Text, uint32_t Inserted, uint32_t After)
{
    if (Buffer->ReadOnly)
        return true;

    if (!Removed && !Inserted)
        return true;

    if (Inserted > Removed && !BufferReserve(Buffer, Inserted - Removed))
        return false;

    uint64_t Size = sizeof(editor_undo) + ((uint64_t)Removed + Inserted) * 4 + 4;
    if (Size > UNDO_CAPACITY) {
        Buffer->UndoAt = Buffer->UndoSize = 0;
        Buffer->UndoGroup = false;
    } else {
        if (!Buffer->UndoAlloc.Begin)
            Buffer->UndoAlloc = AllocAlloc(UNDO_CAPACITY);

        if (Buffer->UndoAt + Size > UNDO_CAPACITY) {
            Buffer->UndoAt = 0;
            Buffer->UndoGroup = false;
        }

        Buffer->UndoAlloc.At = Buffer->UndoAlloc.Begin + Buffer->UndoAt;
        editor_undo* Entry = (editor_undo*)PUSH_ALLOC_UNINITIALIZED(&Buffer->UndoAlloc, uint32_t, Size / 4);
        *Entry = editor_undo{At, Removed, Inserted, Buffer->Point, After, Buffer->UndoGroup ? 0u : 1u};
        uint32_t* Data = (uint32_t*)(Entry + 1);
        for (uint32_t i = 0; i < Removed; ++i)
            Data[i] = BufferRaw(Buffer, At + i);

        if (Inserted)
            memcpy(Data + Removed, Text, Inserted * 4);

        Data[Removed + Inserted] = (uint32_t)Size;
        Buffer->UndoAt += Size;
        Buffer->UndoSize = Buffer->UndoAt;
        Buffer->UndoGroup = true;
    }

    BufferReplace(Buffer, At, Removed, Text, Inserted);
    BufferSeek(Buffer, After);
    Buffer->MarkActive = false;
    return true;
}

static void
BufferUndo(editor_buffer* Buffer, bool Redo)
{
    if (Buffer->ReadOnly)
        return;

    Buffer->UndoGroup = false;
    Buffer->MarkActive = false;
    if (Redo) {
        while (Buffer->UndoAt < Buffer->UndoSize) {
            editor_undo* Entry = (editor_undo*)(Buffer->UndoAlloc.Begin + Buffer->UndoAt);
            uint32_t Size = sizeof(editor_undo) + (Entry->Removed + Entry->Inserted) * 4 + 4;
            if (!BufferReplace(Buffer, Entry->At, Entry->Removed, (uint32_t*)(Entry + 1) + Entry->Removed, Entry->Inserted))
                break;

            BufferSeek(Buffer, Entry->After);
            Buffer->UndoAt += Size;
            if (Buffer->UndoAt == Buffer->UndoSize || ((editor_undo*)(Buffer->UndoAlloc.Begin + Buffer->UndoAt))->Group)
                break;
        }
    } else {
        while (Buffer->UndoAt) {
            uint32_t Size;
            memcpy(&Size, Buffer->UndoAlloc.Begin + Buffer->UndoAt - 4, 4);
            editor_undo* Entry = (editor_undo*)(Buffer->UndoAlloc.Begin + Buffer->UndoAt - Size);
            if (!BufferReplace(Buffer, Entry->At, Entry->Inserted, (uint32_t*)(Entry + 1), Entry->Removed))
                break;

            BufferSeek(Buffer, Entry->Before);
            Buffer->UndoAt -= Size;
            if (Entry->Group)
                break;
        }
    }
}

static bool
BufferKill(editor_buffer* Buffer, uint32_t At, uint32_t End, bool Copy, bool Backward)
{
    uint32_t Size = End - At;
    if (!Size)
        return true;

    bool Append = Buffer->LastCommand == 1 && !Copy;
    uint32_t Head = Append || !Buffer->KillSize ? Buffer->KillHead : (Buffer->KillHead + 1) % KILL_COUNT;
    editor_kill* Kill = Buffer->Kills + Head;
    uint32_t OldSize = Append ? Kill->Size : 0;
    if (Size > KILL_CAPACITY - OldSize)
        return false;

    if (!Kill->Memory.Begin)
        Kill->Memory = AllocAlloc(KILL_CAPACITY * 4);

    RewindAlloc(&Kill->Memory);
    Kill->Text = PUSH_ALLOC_UNINITIALIZED(&Kill->Memory, uint32_t, OldSize + Size);
    if (Append && Backward)
        memmove(Kill->Text + Size, Kill->Text, OldSize * 4);

    uint32_t Offset = Append && !Backward ? OldSize : 0;
    for (uint32_t i = 0; i < Size; ++i)
        Kill->Text[Offset + i] = BufferRaw(Buffer, At + i);

    Kill->Size = OldSize + Size;
    Buffer->KillHead = Head;
    if (!Append)
        Buffer->KillSize = MIN(Buffer->KillSize + 1, KILL_COUNT);

    Buffer->MarkActive = false;
    if (!Copy && !BufferEdit(Buffer, At, Size, nullptr, 0, At))
        return false;

    Buffer->LastCommand = Copy ? 0 : 1;
    return true;
}

static bool
BufferYank(editor_buffer* Buffer, bool Rotate)
{
    if (!Buffer->KillSize || (Rotate && Buffer->LastCommand != 2))
        return true;

    uint32_t Index = Rotate ? (Buffer->YankIndex + 1) % Buffer->KillSize : 0;
    editor_kill* Kill = Buffer->Kills + (Buffer->KillHead + KILL_COUNT - Index) % KILL_COUNT;
    uint32_t At = Rotate ? Buffer->YankBegin : Buffer->Point;
    if (!BufferEdit(Buffer, At, Rotate ? Buffer->YankSize : 0, Kill->Text, Kill->Size, At + Kill->Size))
        return false;

    Buffer->Mark = At;
    Buffer->YankBegin = At;
    Buffer->YankSize = Kill->Size;
    Buffer->YankIndex = Index;
    Buffer->LastCommand = 2;
    return true;
}

static uint32_t
BufferFold(uint32_t Cp)
{
    if (Cp < 128)
        return Cp >= 'A' && Cp <= 'Z' ? Cp + 32 : Cp;

    return BufferCase(Cp, false);
}

static bool
BufferSearchMatch(editor_buffer* Buffer, uint32_t At, bool Fold)
{
    for (uint32_t i = 0; i < Buffer->SearchSize; ++i) {
        uint32_t Cp = BufferAt(Buffer, At + i);
        if ((Fold ? BufferFold(Cp) : Cp) != Buffer->Search[i])
            return false;
    }

    return true;
}

static void
BufferSearchFind(editor_buffer* Buffer, bool Repeat)
{
    uint32_t Size = BufferSize(Buffer);
    uint32_t Count = Buffer->SearchSize;
    if (!Count) {
        BufferSeek(Buffer, Buffer->SearchOrigin);
        Buffer->SearchFailed = false;
        return;
    }

    bool Fold = true;
    for (uint32_t i = 0; i < Buffer->SearchSize; ++i) {
        if (BufferFold(Buffer->Search[i]) != Buffer->Search[i])
            Fold = false;
    }

    uint32_t At = Repeat ? Buffer->Point : Buffer->SearchOrigin;
    if (Buffer->SearchBackward) {
        At = Repeat ? (At ? At - 1 : UINT32_MAX) : MIN(At, Size - MIN(Size, Count));
    }

    for (uint32_t i = 0; i <= Size; ++i) {
        if (At > Size)
            At = Buffer->SearchBackward ? Size : 0;

        if (Count <= Size - At && BufferSearchMatch(Buffer, At, Fold)) {
            Buffer->SearchStart = At;
            BufferSeek(Buffer, Buffer->SearchBackward ? At : At + Count);
            Buffer->SearchFailed = false;
            return;
        }

        At += Buffer->SearchBackward ? -1 : 1;
    }

    Buffer->SearchFailed = true;
}

static bool
BufferBlankLine(editor_buffer* Buffer, uint32_t At)
{
    uint32_t End = BufferLineEnd(Buffer, At);
    while (At < End && BufferSpace(BufferAt(Buffer, At)))
        ++At;

    return At == End;
}

static void
BufferParagraph(editor_buffer* Buffer, bool Backward)
{
    uint32_t At = BufferLineStart(Buffer, Buffer->Point);
    if (Backward) {
        if (At && Buffer->Point == At)
            At = BufferLineStart(Buffer, At - 1);

        while (At && BufferBlankLine(Buffer, At))
            At = BufferLineStart(Buffer, At - 1);

        while (At && !BufferBlankLine(Buffer, At))
            At = BufferLineStart(Buffer, At - 1);
    } else {
        uint32_t Size = BufferSize(Buffer);
        while (At < Size && BufferBlankLine(Buffer, At))
            At = MIN(BufferLineEnd(Buffer, At) + 1, Size);

        while (At < Size && !BufferBlankLine(Buffer, At))
            At = MIN(BufferLineEnd(Buffer, At) + 1, Size);
    }

    BufferSeek(Buffer, At);
    Buffer->Vertical = false;
}

static bool
BufferChangeCase(editor_buffer* Buffer, uint32_t Command, bool Backward)
{
    uint32_t Point = Buffer->Point;
    uint32_t Other = BufferWordEnd(Buffer, Point, Backward);
    uint32_t At = MIN(Point, Other);
    uint32_t End = MAX(Point, Other);
    if (At == End)
        return true;

    uint32_t Size = End - At;
    if (Size > KILL_CAPACITY)
        return false;

    if (!Buffer->WorkAlloc.Begin)
        Buffer->WorkAlloc = AllocAlloc(KILL_CAPACITY * 4);

    RewindAlloc(&Buffer->WorkAlloc);
    uint32_t* Text = PUSH_ALLOC_UNINITIALIZED(&Buffer->WorkAlloc, uint32_t, Size);
    bool First = true;
    for (uint32_t i = 0; i < Size; ++i) {
        uint32_t Raw = BufferRaw(Buffer, At + i);
        uint32_t Cp = Raw & BUFFER_CODEPOINT;
        Text[i] = (Raw & ~BUFFER_CODEPOINT) | BufferCase(Cp, Command == 'u' || (Command == 'c' && First));
        if (BufferWord(Cp))
            First = false;
    }

    return BufferEdit(Buffer, At, Size, Text, Size, Backward ? Point : End);
}

static bool
BufferTranspose(editor_buffer* Buffer, bool Words)
{
    uint32_t Size = BufferSize(Buffer);
    uint32_t Point = Buffer->Point;
    if (Words) {
        uint32_t End = BufferWordEnd(Buffer, Point, false);
        uint32_t Second = BufferWordEnd(Buffer, End, true);
        uint32_t Middle = Second;
        while (Middle && !BufferWord(BufferAt(Buffer, Middle - 1)))
            --Middle;

        uint32_t Start = BufferWordEnd(Buffer, Middle, true);
        if (Start == Middle || Second == End || Middle > Second)
            return true;

        uint32_t Count = End - Start;
        if (Count > KILL_CAPACITY)
            return false;

        if (!Buffer->WorkAlloc.Begin)
            Buffer->WorkAlloc = AllocAlloc(KILL_CAPACITY * 4);

        RewindAlloc(&Buffer->WorkAlloc);
        uint32_t* Text = PUSH_ALLOC_UNINITIALIZED(&Buffer->WorkAlloc, uint32_t, Count);
        uint32_t Out = 0;
        for (uint32_t At = Second; At < End; ++At)
            Text[Out++] = BufferRaw(Buffer, At);

        for (uint32_t At = Middle; At < Second; ++At)
            Text[Out++] = BufferRaw(Buffer, At);

        for (uint32_t At = Start; At < Middle; ++At)
            Text[Out++] = BufferRaw(Buffer, At);

        return BufferEdit(Buffer, Start, Count, Text, Count, End);
    }

    uint32_t At = Point;
    if (At == Size || (At < Size && BufferAt(Buffer, At) == '\n')) {
        if (!At)
            return true;

        --At;
    }

    if (!At)
        return true;

    uint32_t Text[]{BufferRaw(Buffer, At), BufferRaw(Buffer, At - 1)};
    return BufferEdit(Buffer, At - 1, 2, Text, 2, At + 1);
}

static bool
BufferCommand(editor_buffer* Buffer, uint32_t Cp, bool Meta, bool Extended)
{
    uint32_t Previous = Buffer->LastCommand;
    Buffer->LastCommand = 0;
    Buffer->UndoGroup = false;
    int32_t Count = Buffer->ArgumentActive ? (Buffer->ArgumentNegative ? -Buffer->Argument : Buffer->Argument) : 1;
    Buffer->ArgumentActive = Buffer->ArgumentDigits = Buffer->ArgumentNegative = false;
    if (!Count)
        return true;

    if (Extended) {
        if (Cp == 'u' || Cp == 31)
            BufferUndo(Buffer, false);

        return true;
    }

    for (int32_t n = 0; n < (Count < 0 ? -Count : Count); ++n) {
        bool Backward = Count < 0;
        uint32_t Point = Buffer->Point;
        uint32_t Size = BufferSize(Buffer);
        if (Meta) {
            if (Cp == 'f' || Cp == 'b') {
                BufferSeek(Buffer, BufferWordEnd(Buffer, Point, (Cp == 'b') != Backward));
                Buffer->Vertical = false;
            } else if (Cp == '<' || Cp == '>') {
                Buffer->Mark = Point;
                BufferSeek(Buffer, Cp == '<' ? 0 : Size);
                Buffer->Vertical = false;
            } else if (Cp == 'd' || Cp == 127 || Cp == 8) {
                bool Back = (Cp != 'd') != Backward;
                uint32_t End = BufferWordEnd(Buffer, Point, Back);
                Buffer->LastCommand = Previous;
                if (!BufferKill(Buffer, MIN(Point, End), MAX(Point, End), false, Back))
                    return false;

                Previous = Buffer->LastCommand;
            } else if (Cp == 'w') {
                if (Buffer->MarkActive && !BufferKill(Buffer, MIN(Point, Buffer->Mark), MAX(Point, Buffer->Mark), true, false))
                    return false;
            } else if (Cp == 'y') {
                Buffer->LastCommand = Previous;
                if (!BufferYank(Buffer, true))
                    return false;

                Previous = Buffer->LastCommand;
            } else if (Cp == 'l' || Cp == 'u' || Cp == 'c') {
                if (!BufferChangeCase(Buffer, Cp, Backward))
                    return false;
            } else if (Cp == 'm') {
                uint32_t At = BufferLineStart(Buffer, Point);
                uint32_t End = BufferLineEnd(Buffer, Point);
                while (At < End && (BufferAt(Buffer, At) == ' ' || BufferAt(Buffer, At) == '\t'))
                    ++At;

                BufferSeek(Buffer, At);
                Buffer->Vertical = false;
            } else if (Cp == 't') {
                if (!BufferTranspose(Buffer, true))
                    return false;
            } else if (Cp == 'v') {
                uint32_t Lines = Buffer->ViewRows > 2 ? Buffer->ViewRows - 2 : 1;
                for (uint32_t i = 0; i < Lines; ++i)
                    BufferVertical(Buffer, Backward);
            } else if (Cp == '{' || Cp == '}') {
                BufferParagraph(Buffer, (Cp == '{') != Backward);
            } else if (Cp == 'h') {
                uint32_t Start = BufferLineStart(Buffer, Point);
                while (Start < Size && BufferBlankLine(Buffer, Start))
                    Start = MIN(BufferLineEnd(Buffer, Start) + 1, Size);

                while (Start) {
                    uint32_t PreviousLine = BufferLineStart(Buffer, Start - 1);
                    if (BufferBlankLine(Buffer, PreviousLine))
                        break;

                    Start = PreviousLine;
                }

                uint32_t End = Start;
                while (End < Size && !BufferBlankLine(Buffer, End))
                    End = MIN(BufferLineEnd(Buffer, End) + 1, Size);

                Buffer->Mark = End;
                BufferSeek(Buffer, Start);
                Buffer->Vertical = false;
                Buffer->MarkActive = true;
            } else if (Cp == '_') {
                BufferUndo(Buffer, true);
            } else if (Cp == '\\' || Cp == ' ') {
                uint32_t Start = Point;
                uint32_t End = Point;
                while (Start && (BufferAt(Buffer, Start - 1) == ' ' || BufferAt(Buffer, Start - 1) == '\t'))
                    --Start;

                while (End < Size && (BufferAt(Buffer, End) == ' ' || BufferAt(Buffer, End) == '\t'))
                    ++End;

                uint32_t Space = ' ';
                uint32_t Inserted = Cp == ' ' ? 1 : 0;
                if (!BufferEdit(Buffer, Start, End - Start, &Space, Inserted, Start + Inserted))
                    return false;
            }
        } else if (Cp == 14 || Cp == 16) {
            BufferVertical(Buffer, (Cp == 14) != Backward);
        } else if (Cp == 6 || Cp == 2) {
            bool Back = (Cp == 2) != Backward;
            BufferSeek(Buffer, Back ? Point - (Point > 0) : Point + (Point < Size));
            Buffer->Vertical = false;
        } else if (Cp == 1 || Cp == 5) {
            uint32_t At = BufferLineStart(Buffer, Point);
            if (Cp == 1) {
                uint32_t Indent = At;
                uint32_t End = BufferLineEnd(Buffer, Point);
                while (Indent < End && (BufferAt(Buffer, Indent) == ' ' || BufferAt(Buffer, Indent) == '\t'))
                    ++Indent;

                if (Point != Indent)
                    At = Indent;
            } else {
                At = BufferLineEnd(Buffer, Point);
            }

            BufferSeek(Buffer, At);
            Buffer->Vertical = false;
        } else if (Cp == 127 || Cp == 8 || Cp == 4) {
            bool Back = (Cp != 4) != Backward;
            if ((Back && Point) || (!Back && Point < Size)) {
                uint32_t At = Back ? Point - 1 : Point;
                if (!BufferEdit(Buffer, At, 1, nullptr, 0, At))
                    return false;
            }
        } else if (Cp == 11) {
            bool Back = Backward;
            uint32_t End = Back ? BufferLineStart(Buffer, Point) : BufferLineEnd(Buffer, Point);
            if (!Back && End == Point && End < Size)
                ++End;

            Buffer->LastCommand = Previous;
            if (!BufferKill(Buffer, MIN(Point, End), MAX(Point, End), false, Back))
                return false;

            Previous = Buffer->LastCommand;
        } else if (Cp == 23) {
            if (Buffer->MarkActive) {
                Buffer->LastCommand = Previous;
                if (!BufferKill(Buffer, MIN(Point, Buffer->Mark), MAX(Point, Buffer->Mark), false, Buffer->Mark < Point))
                    return false;

                Previous = Buffer->LastCommand;
            }
        } else if (Cp == 25) {
            if (!BufferYank(Buffer, false))
                return false;

            Previous = Buffer->LastCommand;
        } else if (Cp == 0) {
            Buffer->Mark = Point;
            Buffer->MarkActive = true;
        } else if (Cp == 7) {
            Buffer->MarkActive = false;
            Buffer->Prefix = 0;
        } else if (Cp == 12) {
            Buffer->Recenter = true;
        } else if (Cp == 15) {
            uint32_t Newline = '\n';
            if (!BufferEdit(Buffer, Point, 0, &Newline, 1, Point))
                return false;
        } else if (Cp == 20) {
            if (!BufferTranspose(Buffer, false))
                return false;
        } else if (Cp == 22) {
            uint32_t Lines = Buffer->ViewRows > 2 ? Buffer->ViewRows - 2 : 1;
            for (uint32_t i = 0; i < Lines; ++i)
                BufferVertical(Buffer, !Backward);
        } else if (Cp == 31) {
            BufferUndo(Buffer, false);
        } else if (Cp == 19 || Cp == 18) {
            if (Buffer->SearchSize) {
                memcpy(Buffer->PreviousSearch, Buffer->Search, Buffer->SearchSize * 4);
                Buffer->PreviousSearchSize = Buffer->SearchSize;
            }

            Buffer->SearchOrigin = Buffer->SearchStart = Point;
            Buffer->SearchSize = 0;
            Buffer->Searching = true;
            Buffer->SearchBackward = Cp == 18;
            Buffer->SearchFailed = false;
        }
    }

    return true;
}

static bool
BufferCodepoint(editor_buffer* Buffer, uint32_t Cp)
{
    if (Buffer->Pasting) {
        uint32_t Text = Cp == '\r' ? '\n' : Cp;
        if (Text < 32 && Text != '\n' && Text != '\t')
            return true;

        uint32_t Count = Text == '\t' ? 4 - BufferColumn(Buffer) % 4 : 1;
        uint32_t Value = Text == '\t' ? ' ' : Text;
        for (uint32_t i = 0; i < Count; ++i) {
            if (!BufferEdit(Buffer, Buffer->Point, 0, &Value, 1, Buffer->Point + 1))
                return false;
        }

        return true;
    }

    if (Buffer->Prefix == 3) {
        if (Cp >= '0' && Cp <= '9') {
            Buffer->EscapeNumber = MIN(Buffer->EscapeNumber * 10 + Cp - '0', 1u << 20);
        } else {
            if (Cp == 'p') {
                Buffer->PasteRemaining = Buffer->EscapeNumber;
                Buffer->UndoGroup = false;
                Buffer->LastCommand = 0;
            }

            Buffer->Prefix = 0;
        }

        return true;
    }

    if (Buffer->Prefix == 1 && Cp == '[') {
        Buffer->Prefix = 3;
        Buffer->EscapeNumber = 0;
        return true;
    }

    if (Buffer->Searching) {
        if (Cp == 7) {
            BufferSeek(Buffer, Buffer->SearchOrigin);
            Buffer->Searching = false;
        } else if (Cp == '\r' || Cp == '\n') {
            Buffer->Mark = Buffer->SearchOrigin;
            Buffer->Searching = false;
        } else if (Cp == 19 || Cp == 18) {
            Buffer->SearchBackward = Cp == 18;
            bool Repeat = Buffer->SearchSize != 0;
            if (!Repeat) {
                Buffer->SearchSize = Buffer->PreviousSearchSize;
                memcpy(Buffer->Search, Buffer->PreviousSearch, Buffer->SearchSize * 4);
            }

            BufferSearchFind(Buffer, Repeat);
        } else if (Cp == 127 || Cp == 8) {
            if (Buffer->SearchSize)
                --Buffer->SearchSize;

            BufferSearchFind(Buffer, false);
        } else if (Cp >= 32 && Buffer->SearchSize < SEARCH_CAPACITY) {
            Buffer->Search[Buffer->SearchSize++] = Cp;
            BufferSearchFind(Buffer, false);
        } else {
            Buffer->Searching = false;
            return BufferCodepoint(Buffer, Cp);
        }

        return true;
    }

    if (Cp == 7) {
        Buffer->Prefix = 0;
        Buffer->ArgumentActive = false;
        Buffer->ArgumentDigits = Buffer->ArgumentNegative = false;
        return BufferCommand(Buffer, Cp, false, false);
    }

    uint32_t Prefix = Buffer->Prefix;
    Buffer->Prefix = 0;
    if (Cp == 27) {
        Buffer->Prefix = 1;
        Buffer->UndoGroup = false;
        return true;
    }

    if (Prefix == 2) {
        Buffer->LastCommand = 0;
        if (Cp == 24) {
            uint32_t Point = Buffer->Point;
            BufferSeek(Buffer, MIN(Buffer->Mark, BufferSize(Buffer)));
            Buffer->Mark = Point;
            Buffer->MarkActive = true;
            Buffer->Vertical = false;
            Buffer->UndoGroup = false;
            return true;
        }

        if (Cp == 'h') {
            BufferSeek(Buffer, 0);
            Buffer->Mark = BufferSize(Buffer);
            Buffer->MarkActive = true;
            Buffer->Vertical = false;
            Buffer->UndoGroup = false;
            return true;
        }

        return BufferCommand(Buffer, Cp, false, true);
    }

    if ((Prefix == 1 && ((Cp >= '0' && Cp <= '9') || Cp == '-')) ||
        (Buffer->ArgumentActive && ((Cp >= '0' && Cp <= '9') || Cp == '-'))) {
        if (!Buffer->ArgumentActive) {
            Buffer->ArgumentActive = true;
            Buffer->Argument = 1;
            Buffer->ArgumentDigits = false;
            Buffer->ArgumentNegative = false;
        }

        if (Cp == '-') {
            Buffer->ArgumentNegative = !Buffer->ArgumentNegative;
        } else {
            Buffer->Argument = MIN((Buffer->ArgumentDigits ? Buffer->Argument * 10 : 0) + (int32_t)Cp - '0', ARGUMENT_LIMIT);
            Buffer->ArgumentDigits = true;
        }

        return true;
    }

    if (!Prefix && Cp == 21) {
        Buffer->UndoGroup = false;
        Buffer->LastCommand = 0;
        Buffer->Argument = Buffer->ArgumentActive ? MIN(Buffer->Argument * 4, ARGUMENT_LIMIT) : 4;
        Buffer->ArgumentActive = true;
        return true;
    }

    if (!Prefix && Cp == 24) {
        Buffer->Prefix = 2;
        Buffer->UndoGroup = false;
        return true;
    }

    if (Prefix || (Cp < 32 && Cp != '\t' && Cp != '\r' && Cp != '\n') || Cp == 127)
        return BufferCommand(Buffer, Cp, Prefix == 1, false);

    int32_t Count = Buffer->ArgumentActive ? (Buffer->ArgumentNegative ? -Buffer->Argument : Buffer->Argument) : 1;
    Buffer->ArgumentActive = Buffer->ArgumentDigits = Buffer->ArgumentNegative = false;
    Buffer->LastCommand = 0;
    for (int32_t i = 0; i < Count; ++i) {
        uint32_t Text = Cp == '\r' ? '\n' : Cp;
        uint32_t Spaces = Cp == '\t' ? 4 - BufferColumn(Buffer) % 4 : 1;
        for (uint32_t n = 0; n < Spaces; ++n) {
            uint32_t Value = Cp == '\t' ? ' ' : Text;
            if (!BufferEdit(Buffer, Buffer->Point, 0, &Value, 1, Buffer->Point + 1))
                return false;
        }
    }

    if (Cp == '\r' || Cp == '\n')
        Buffer->UndoGroup = false;

    return true;
}

static bool
BufferDispatch(editor_buffer* Buffer, byteview Bytes, bool (*Dispatch)(editor_buffer*, uint32_t))
{
    for (uint64_t i = 0; i < Bytes.Size; ++i) {
        uint32_t Cp = Bytes.Data[i];
        bool Paste = Buffer->PasteRemaining != 0;
        if (Paste)
            --Buffer->PasteRemaining;

        if (Buffer->Utf8Remaining) {
            if ((Cp & 0xc0) != 0x80) {
                Buffer->Utf8Remaining = 0;
                if (!Dispatch(Buffer, 0xfffd))
                    return false;

                if (Paste)
                    ++Buffer->PasteRemaining;

                --i;
                continue;
            }

            Buffer->Utf8 = (Buffer->Utf8 << 6) | (Cp & 63);
            if (--Buffer->Utf8Remaining)
                continue;

            Cp = Buffer->Utf8;
            if (Cp < Buffer->Utf8Minimum || Cp > 0x10ffff || (Cp >= 0xd800 && Cp <= 0xdfff))
                Cp = 0xfffd;
        } else if (Cp >= 0xc2 && Cp <= 0xf4) {
            Buffer->Utf8Remaining = Cp < 0xe0 ? 1 : Cp < 0xf0 ? 2 : 3;
            Buffer->Utf8Minimum = Cp < 0xe0 ? 0x80 : Cp < 0xf0 ? 0x800 : 0x10000;
            Buffer->Utf8 = Cp & (Cp < 0xe0 ? 31 : Cp < 0xf0 ? 15 : 7);
            continue;
        } else if (Cp >= 0x80) {
            Cp = 0xfffd;
        }

        Buffer->Pasting = Paste;
        bool LastCr = Buffer->LastCr;
        Buffer->LastCr = Cp == '\r';
        if (Cp == '\n' && LastCr) {
            if (Paste && !Buffer->PasteRemaining)
                Buffer->UndoGroup = false;

            continue;
        }

        if (!Dispatch(Buffer, Cp))
            return false;

        if (Paste && !Buffer->PasteRemaining)
            Buffer->UndoGroup = false;
    }

    return true;
}


static bool
BufferFeed(editor_buffer* Buffer, byteview Bytes)
{
    return BufferDispatch(Buffer, Bytes, BufferCodepoint);
}
