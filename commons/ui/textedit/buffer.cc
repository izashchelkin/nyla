#define UNDO_CAPACITY (16u << 20)
#define KILL_CAPACITY (1u << 20)
#define KILL_COUNT 16u
#define SEARCH_CAPACITY 256u
#define ARGUMENT_LIMIT 10000
#define BUFFER_CODEPOINT 0x1fffffu

struct editor_kill
{
    alloc     Memory;
    uint32_t* Text;
    uint32_t  Size;
};

struct editor_undo
{
    uint32_t At;
    uint32_t Removed;
    uint32_t Inserted;
    uint32_t Before;
    uint32_t After;
    uint32_t Group;
};

struct editor_buffer
{
    alloc       TextAlloc;
    uint32_t*   Text;
    uint32_t    Capacity;
    uint32_t    GapBegin;
    uint32_t    GapEnd;
    uint32_t    Point;
    uint32_t    Line;
    uint32_t    GoalColumn;
    uint32_t    Utf8;
    uint32_t    Utf8Minimum;
    uint32_t    Utf8Remaining;
    bool        Vertical;
    bool        LastCr;
    alloc       WorkAlloc;
    alloc       UndoAlloc;
    uint32_t    UndoSize;
    uint32_t    UndoAt;
    bool        UndoGroup;
    editor_kill Kills[KILL_COUNT];
    uint32_t    KillHead;
    uint32_t    KillSize;
    uint32_t    YankIndex;
    uint32_t    YankBegin;
    uint32_t    YankSize;
    uint32_t    LastCommand;
    uint32_t    Mark;
    bool        MarkActive;
    uint32_t    Prefix;
    uint32_t    EscapeNumber;
    uint32_t    PasteRemaining;
    bool        Pasting;
    int32_t     Argument;
    bool        ArgumentActive;
    bool        ArgumentDigits;
    bool        ArgumentNegative;
    uint32_t    Search[SEARCH_CAPACITY];
    uint32_t    SearchSize;
    uint32_t    PreviousSearch[SEARCH_CAPACITY];
    uint32_t    PreviousSearchSize;
    uint32_t    SearchOrigin;
    uint32_t    SearchStart;
    bool        Searching;
    bool        SearchBackward;
    bool        SearchFailed;
    uint32_t    ViewRows;
    bool        Recenter;
    uint32_t    VariableWidths;
    bool        ReadOnly;
    uint32_t*   SecondaryPoint;
    uint64_t    Generation;

    alloc     LinesAlloc;
    uint32_t* Lines;
    uint32_t  LineCapacity;
    uint32_t  LineGapBegin;
    uint32_t  LineGapEnd;
};

static uint32_t
BufferSize(editor_buffer* Buffer)
{
    return Buffer->Capacity - (Buffer->GapEnd - Buffer->GapBegin);
}

static uint32_t
BufferRaw(editor_buffer* Buffer, uint32_t At)
{
    uint32_t Size = BufferSize(Buffer);
    DASSERT(At < Size);

    return Buffer->Text[At < Buffer->GapBegin ? At : At + Buffer->GapEnd - Buffer->GapBegin];
}

static uint32_t
BufferAt(editor_buffer* Buffer, uint32_t At)
{
    return BufferRaw(Buffer, At) & BUFFER_CODEPOINT;
}

static bool
BufferReserve(editor_buffer* Buffer, uint32_t Count)
{
    if (Buffer->GapEnd - Buffer->GapBegin >= Count)
        return true;

    uint32_t Limit = MEMCHUNK_SIZE / sizeof(uint32_t);
    if (Count > Limit - BufferSize(Buffer))
        return false;

    uint32_t Capacity = Buffer->Capacity ? MIN(Buffer->Capacity * 2, Limit) : 4096;
    Capacity = MAX(Capacity, BufferSize(Buffer) + Count);

    if (!Buffer->TextAlloc.Begin)
        Buffer->TextAlloc = AllocAlloc(MEMCHUNK_SIZE);

    PUSH_ALLOC_UNINITIALIZED(&Buffer->TextAlloc, uint32_t, Capacity - Buffer->Capacity);
    Buffer->Text = (uint32_t*)Buffer->TextAlloc.Begin;

    uint32_t Tail = Buffer->Capacity - Buffer->GapEnd;
    memmove(Buffer->Text + Capacity - Tail, Buffer->Text + Buffer->GapEnd, Tail * sizeof(uint32_t));
    Buffer->GapEnd   = Capacity - Tail;
    Buffer->Capacity = Capacity;
    return true;
}

static uint32_t
BufferLineCount(editor_buffer* Buffer)
{
    return Buffer->LineCapacity - Buffer->LineGapEnd + Buffer->LineGapBegin + 1;
}

static uint32_t
BufferLineOffset(editor_buffer* Buffer, uint32_t Line)
{
    if (!Line)
        return 0;

    if (Line <= Buffer->LineGapBegin)
        return Buffer->Lines[Line - 1];

    uint32_t Index = Buffer->LineGapEnd + Line - Buffer->LineGapBegin - 1;
    return BufferSize(Buffer) - Buffer->Lines[Index];
}

static uint32_t
BufferLineAt(editor_buffer* Buffer, uint32_t At)
{
    uint32_t Low = 0;
    uint32_t High = BufferLineCount(Buffer);
    while (Low + 1 < High) {
        uint32_t Mid = Low + (High - Low) / 2;
        if (BufferLineOffset(Buffer, Mid) <= At)
            Low = Mid;
        else
            High = Mid;
    }

    return Low;
}

static void
BufferSeek(editor_buffer* Buffer, uint32_t At)
{
    uint32_t Size = BufferSize(Buffer);
    DASSERT(At <= Size);
    if (At == Buffer->Point)
        return;

    if (At == Buffer->Point + 1)
        Buffer->Line += BufferAt(Buffer, Buffer->Point) == '\n';
    else if (At + 1 == Buffer->Point)
        Buffer->Line -= BufferAt(Buffer, At) == '\n';
    else
        Buffer->Line = BufferLineAt(Buffer, At);

    Buffer->Point = At;
}

static void
BufferMoveGap(editor_buffer* Buffer)
{
    uint32_t At = Buffer->Point;
    if (At == Buffer->GapBegin)
        return;

    uint32_t Size = BufferSize(Buffer);
    while (Buffer->LineGapBegin > Buffer->Line)
        Buffer->Lines[--Buffer->LineGapEnd] = Size - Buffer->Lines[--Buffer->LineGapBegin];

    while (Buffer->LineGapBegin < Buffer->Line)
        Buffer->Lines[Buffer->LineGapBegin++] = Size - Buffer->Lines[Buffer->LineGapEnd++];

    if (At < Buffer->GapBegin) {
        uint32_t Count = Buffer->GapBegin - At;
        memmove(Buffer->Text + Buffer->GapEnd - Count, Buffer->Text + At, Count * sizeof(uint32_t));
        Buffer->GapEnd -= Count;
    } else {
        uint32_t Count = At - Buffer->GapBegin;
        memmove(Buffer->Text + Buffer->GapBegin, Buffer->Text + Buffer->GapEnd, Count * sizeof(uint32_t));
        Buffer->GapEnd += Count;
    }

    Buffer->GapBegin = At;
}

static void
BufferClear(editor_buffer* Buffer)
{
    Buffer->VariableWidths = 0;
    Buffer->GapBegin       = 0;
    Buffer->GapEnd         = Buffer->Capacity;
    Buffer->LineGapBegin   = 0;
    Buffer->LineGapEnd     = Buffer->LineCapacity;
    Buffer->Point          = 0;
    Buffer->Line           = 0;
    Buffer->UndoAt         = 0;
    Buffer->UndoSize       = 0;
    Buffer->UndoGroup      = false;
    Buffer->Mark           = 0;
    Buffer->MarkActive     = false;
    Buffer->Searching      = false;
    Buffer->Vertical       = false;
    ++Buffer->Generation;
}

static void
BufferRemove(editor_buffer* Buffer, uint32_t Count)
{
    BufferMoveGap(Buffer);
    if (!Count)
        return;

    for (uint32_t i = 0; i < Count && Buffer->VariableWidths; ++i) {
        uint32_t Cp = Buffer->Text[Buffer->GapEnd + i] & BUFFER_CODEPOINT;
        Buffer->VariableWidths -= Cp == '\t' || Cp >= 127;
    }

    uint32_t End = BufferLineAt(Buffer, Buffer->Point + Count);
    Buffer->LineGapEnd += End - Buffer->Line;
    Buffer->GapEnd     += Count;
    ++Buffer->Generation;
}

static bool
BufferPut(editor_buffer* Buffer, uint32_t Raw)
{
    if (!BufferReserve(Buffer, 1))
        return false;

    BufferMoveGap(Buffer);
    uint32_t Cp = Raw & BUFFER_CODEPOINT;
    if (Cp == '\n') {
        if (Buffer->LineGapBegin == Buffer->LineGapEnd) {
            uint32_t Capacity = Buffer->LineCapacity ? Buffer->LineCapacity * 2 : 1024;
            if (!Buffer->LinesAlloc.Begin)
                Buffer->LinesAlloc = AllocAlloc(MEMCHUNK_SIZE);

            uint32_t Extra = Capacity - Buffer->LineCapacity;
            PUSH_ALLOC_UNINITIALIZED(&Buffer->LinesAlloc, uint32_t, Extra);
            Buffer->Lines = (uint32_t*)Buffer->LinesAlloc.Begin;
            uint32_t* Tail = Buffer->Lines + Buffer->LineGapEnd;
            memmove(Tail + Extra, Tail, (Buffer->LineCapacity - Buffer->LineGapEnd) * sizeof(uint32_t));
            Buffer->LineGapEnd  += Extra;
            Buffer->LineCapacity = Capacity;
        }

        Buffer->Lines[Buffer->LineGapBegin++] = Buffer->Point + 1;
        ++Buffer->Line;
    }

    Buffer->VariableWidths += Cp == '\t' || Cp >= 127;
    Buffer->Text[Buffer->GapBegin++] = Raw;
    ++Buffer->Point;
    ++Buffer->Generation;
    Buffer->Vertical = false;
    return true;
}

static uint32_t
BufferLineStart(editor_buffer* Buffer, uint32_t At)
{
    return BufferLineOffset(Buffer, BufferLineAt(Buffer, At));
}

static uint32_t
BufferLineEnd(editor_buffer* Buffer, uint32_t At)
{
    uint32_t Next = BufferLineAt(Buffer, At) + 1;
    return Next < BufferLineCount(Buffer) ? BufferLineOffset(Buffer, Next) - 1 : BufferSize(Buffer);
}

static uint32_t
BufferWidth(uint32_t Cp, uint32_t Column)
{
    return Cp == '\t' ? 4 - Column % 4 : CodepointWidth(Cp);
}

static uint32_t
BufferColumnAt(editor_buffer* Buffer, uint32_t Point)
{
    uint32_t Start = BufferLineStart(Buffer, Point);
    if (!Buffer->VariableWidths)
        return Point - Start;

    uint32_t Column = 0;
    for (uint32_t i = Start; i < Point; ++i)
        Column += BufferWidth(BufferAt(Buffer, i), Column);

    return Column;
}

static uint32_t
BufferColumn(editor_buffer* Buffer)
{
    return BufferColumnAt(Buffer, Buffer->Point);
}

static void
BufferVertical(editor_buffer* Buffer, bool Down)
{
    if (!Buffer->Vertical)
        Buffer->GoalColumn = BufferColumn(Buffer);

    Buffer->Vertical = true;
    uint32_t Count = BufferLineCount(Buffer);
    if (Down ? Buffer->Line + 1 == Count : !Buffer->Line)
        return;

    uint32_t Line = Down ? Buffer->Line + 1 : Buffer->Line - 1;
    uint32_t At = BufferLineOffset(Buffer, Line);
    uint32_t End = Line + 1 < Count ? BufferLineOffset(Buffer, Line + 1) - 1 : BufferSize(Buffer);
    uint32_t Column = 0;
    if (!Buffer->VariableWidths)
        At = MIN(At + Buffer->GoalColumn, End);

    while (Buffer->VariableWidths && At < End) {
        uint32_t Width = BufferWidth(BufferAt(Buffer, At), Column);
        if (Column + Width > Buffer->GoalColumn)
            break;

        Column += Width;
        ++At;
    }

    Buffer->Point = At;
    Buffer->Line  = Line;
}

