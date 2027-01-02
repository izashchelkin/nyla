#define DIFF_NONE UINT32_MAX
#define DIFF_MAX_EDITS 2048

struct diff_text
{
    char*     Data;
    uint32_t  Size;
    uint32_t* Lines;
    uint32_t  LinesCount;
};

struct diff_range
{
    uint32_t Left;
    uint32_t LeftEnd;
    uint32_t Right;
    uint32_t RightEnd;
};

struct diff_ids
{
    uint32_t* Left;
    uint32_t* Right;
    uint32_t  Count;
};

static byteview
DiffLine(diff_text* Text, uint32_t Line)
{
    uint32_t From = Text->Lines[Line];

    return byteview{(uint8_t*)Text->Data + From, Text->Lines[Line + 1] - From};
}

static uint32_t
DiffHash(uint8_t* Data, uint64_t Size)
{
    uint32_t Hash = 2166136261u;
    for (uint64_t i = 0; i < Size; ++i)
        Hash = (Hash ^ Data[i]) * 16777619u;

    return Hash ^ (Hash >> 15);
}

static diff_ids
DiffIntern(alloc* Work, diff_text* Left, diff_text* Right)
{
    uint32_t Total = Left->LinesCount + Right->LinesCount;
    uint32_t Slots = 16;
    while (Slots < Total * 2)
        Slots *= 2;

    diff_ids Ids{};
    Ids.Left = PUSH_ALLOC_UNINITIALIZED(Work, uint32_t, Left->LinesCount + 1);
    Ids.Right = PUSH_ALLOC_UNINITIALIZED(Work, uint32_t, Right->LinesCount + 1);
    uint32_t* Table = PUSH_ALLOC(Work, uint32_t, Slots);
    byteview* Known = PUSH_ALLOC_UNINITIALIZED(Work, byteview, Total + 1);

    for (uint32_t i = 0; i < Total; ++i) {
        bool Second = i >= Left->LinesCount;
        byteview Line = Second ? DiffLine(Right, i - Left->LinesCount) : DiffLine(Left, i);
        uint32_t Slot = DiffHash(Line.Data, Line.Size) & (Slots - 1);
        while (Table[Slot] && CompareBytes(Known + Table[Slot] - 1, &Line))
            Slot = (Slot + 1) & (Slots - 1);

        if (!Table[Slot]) {
            Known[Ids.Count] = Line;
            Table[Slot] = ++Ids.Count;
        }

        uint32_t Id = Table[Slot] - 1;
        if (Second)
            Ids.Right[i - Left->LinesCount] = Id;
        else
            Ids.Left[i] = Id;
    }

    return Ids;
}

static bool
DiffShortest(alloc* Work, uint32_t* Left, uint32_t LeftCount, uint32_t* Right, uint32_t RightCount, bool* LeftChanged,
             bool* RightChanged)
{
    uint8_t* Mark = Work->At;
    int64_t Limit = MIN((int64_t)LeftCount + RightCount, (int64_t)DIFF_MAX_EDITS);
    int32_t** Trace = PUSH_ALLOC(Work, int32_t*, Limit + 1);
    int64_t Edits = -1;

    for (int64_t d = 0; d <= Limit && Edits < 0; ++d) {
        int32_t* Now = PUSH_ALLOC_UNINITIALIZED(Work, int32_t, d + 1);
        int32_t* Before = d ? Trace[d - 1] : nullptr;
        Trace[d] = Now;

        for (int64_t i = 0; i <= d; ++i) {
            int64_t Diagonal = i * 2 - d;
            int64_t x = 0;
            if (d) {
                bool Down = i == 0 || (i != d && Before[i - 1] < Before[i]);
                x = Down ? Before[i] : Before[i - 1] + 1;
            }

            int64_t y = x - Diagonal;
            while (x < LeftCount && y < RightCount && Left[x] == Right[y]) {
                ++x;
                ++y;
            }

            Now[i] = (int32_t)x;
            if (x >= LeftCount && y >= RightCount) {
                Edits = d;
                break;
            }
        }
    }

    int64_t x = LeftCount;
    int64_t y = RightCount;
    for (int64_t d = Edits; d > 0; --d) {
        int32_t* Before = Trace[d - 1];
        int64_t i = (x - y + d) / 2;
        bool Down = i == 0 || (i != d && Before[i - 1] < Before[i]);
        if (Down) {
            x = Before[i];
            y = x - ((i * 2 - d) + 1);
            RightChanged[y] = true;
        } else {
            x = Before[i - 1];
            y = x - ((i * 2 - d) - 1);
            LeftChanged[x] = true;
        }
    }

    Work->At = Mark;

    return Edits >= 0;
}

static uint32_t
DiffAnchors(uint32_t* Places, uint32_t Count, uint32_t* Tails, uint32_t* Previous, uint32_t* Chain)
{
    uint32_t Length = 0;
    for (uint32_t i = 0; i < Count; ++i) {
        uint32_t Low = 0;
        uint32_t High = Length;
        while (Low < High) {
            uint32_t Middle = (Low + High) / 2;
            if (Places[Tails[Middle]] < Places[i])
                Low = Middle + 1;
            else
                High = Middle;
        }

        Previous[i] = Low ? Tails[Low - 1] : DIFF_NONE;
        Tails[Low] = i;
        Length = MAX(Length, Low + 1);
    }

    uint32_t At = Length ? Tails[Length - 1] : DIFF_NONE;
    for (uint32_t i = Length; i > 0; --i) {
        Chain[i - 1] = At;
        At = Previous[At];
    }

    return Length;
}

static void
DiffMark(alloc* Work, diff_ids* Ids, uint32_t LeftCount, uint32_t RightCount, bool* LeftChanged, bool* RightChanged)
{
    uint32_t Capacity = LeftCount + RightCount + 1;
    uint32_t Unique = MIN(LeftCount, RightCount) + 1;
    diff_range* Stack = PUSH_ALLOC_UNINITIALIZED(Work, diff_range, Capacity);
    uint32_t* LeftUses = PUSH_ALLOC(Work, uint32_t, Ids->Count + 1);
    uint32_t* RightUses = PUSH_ALLOC(Work, uint32_t, Ids->Count + 1);
    uint32_t* RightAt = PUSH_ALLOC_UNINITIALIZED(Work, uint32_t, Ids->Count + 1);
    uint32_t* Lines = PUSH_ALLOC_UNINITIALIZED(Work, uint32_t, Unique);
    uint32_t* Places = PUSH_ALLOC_UNINITIALIZED(Work, uint32_t, Unique);
    uint32_t* Tails = PUSH_ALLOC_UNINITIALIZED(Work, uint32_t, Unique);
    uint32_t* Previous = PUSH_ALLOC_UNINITIALIZED(Work, uint32_t, Unique);
    uint32_t* Chain = PUSH_ALLOC_UNINITIALIZED(Work, uint32_t, Unique);
    uint32_t Depth = 0;
    Stack[Depth++] = diff_range{0, LeftCount, 0, RightCount};

    while (Depth) {
        diff_range Range = Stack[--Depth];
        while (Range.Left < Range.LeftEnd && Range.Right < Range.RightEnd &&
               Ids->Left[Range.Left] == Ids->Right[Range.Right]) {
            ++Range.Left;
            ++Range.Right;
        }

        while (Range.Left < Range.LeftEnd && Range.Right < Range.RightEnd &&
               Ids->Left[Range.LeftEnd - 1] == Ids->Right[Range.RightEnd - 1]) {
            --Range.LeftEnd;
            --Range.RightEnd;
        }

        uint32_t LeftSize = Range.LeftEnd - Range.Left;
        uint32_t RightSize = Range.RightEnd - Range.Right;
        if (!LeftSize || !RightSize) {
            memset(LeftChanged + Range.Left, true, LeftSize);
            memset(RightChanged + Range.Right, true, RightSize);
            continue;
        }

        for (uint32_t i = Range.Left; i < Range.LeftEnd; ++i)
            ++LeftUses[Ids->Left[i]];

        for (uint32_t i = Range.Right; i < Range.RightEnd; ++i) {
            ++RightUses[Ids->Right[i]];
            RightAt[Ids->Right[i]] = i;
        }

        uint32_t Found = 0;
        for (uint32_t i = Range.Left; i < Range.LeftEnd; ++i) {
            uint32_t Id = Ids->Left[i];
            if (LeftUses[Id] == 1 && RightUses[Id] == 1) {
                Lines[Found] = i;
                Places[Found++] = RightAt[Id];
            }
        }

        for (uint32_t i = Range.Left; i < Range.LeftEnd; ++i)
            LeftUses[Ids->Left[i]] = 0;

        for (uint32_t i = Range.Right; i < Range.RightEnd; ++i)
            RightUses[Ids->Right[i]] = 0;

        uint32_t Anchors = DiffAnchors(Places, Found, Tails, Previous, Chain);
        if (!Anchors) {
            bool Solved = DiffShortest(Work, Ids->Left + Range.Left, LeftSize, Ids->Right + Range.Right, RightSize,
                                       LeftChanged + Range.Left, RightChanged + Range.Right);
            if (!Solved) {
                memset(LeftChanged + Range.Left, true, LeftSize);
                memset(RightChanged + Range.Right, true, RightSize);
            }

            continue;
        }

        uint32_t Left = Range.Left;
        uint32_t Right = Range.Right;
        for (uint32_t i = 0; i <= Anchors; ++i) {
            uint32_t LeftEnd = i < Anchors ? Lines[Chain[i]] : Range.LeftEnd;
            uint32_t RightEnd = i < Anchors ? Places[Chain[i]] : Range.RightEnd;
            if (Left < LeftEnd || Right < RightEnd)
                Stack[Depth++] = diff_range{Left, LeftEnd, Right, RightEnd};

            Left = LeftEnd + 1;
            Right = RightEnd + 1;
        }
    }
}
