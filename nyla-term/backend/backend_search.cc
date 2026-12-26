#define SEARCH_CANDIDATE_COUNT 32u
#define SEARCH_TIME_SLICE_US 250u
#define SEARCH_TIME_CHECK_COUNT 256u

static uint32_t
SearchCandidates(uint32_t* Codepoints, uint32_t Count, byteview Text)
{
    DASSERT(Count <= SEARCH_CANDIDATE_COUNT);
    if (!Count || !Text.Size)
        return 0;

    if (Text.Data[0] >= 0x80)
        return 0xffffffffu >> (SEARCH_CANDIDATE_COUNT - Count);

    uint32_t Target = Text.Data[0];
    uint32_t Fold = Target >= 'a' && Target <= 'z' ? 32 : 0;
    uint32_t Mask = 0;
    uint32_t At = 0;

    for (; Count - At >= 8; At += 8)
        Mask |= MaskEqualOr32x8(Codepoints + At, Fold, Target) << At;

    for (; At < Count; ++At)
        Mask |= (uint32_t)((Codepoints[At] | Fold) == Target) << At;

    return Mask;
}

static void
ReleaseSearch(backend_connection* Peer)
{
    if (!Peer->SearchAlloc.Begin)
        return;

    FreeAlloc(&Peer->SearchAlloc);
    ReleaseMemChunkSlot(Peer->SearchAlloc.Begin);
    Peer->SearchAlloc = alloc{};
    Peer->Frozen = nullptr;
    Peer->Search = nullptr;
}

static void
CaptureSearch(backend* Backend, backend_connection* Peer, backend_session* Session)
{
    ReleaseSearch(Peer);
    Peer->SearchAlloc = AllocAlloc(MEMCHUNK_SIZE);
    Peer->Frozen = PUSH_ALLOC(&Peer->SearchAlloc, backend_session, 1);

    backend_session* Frozen = Peer->Frozen;
    Frozen->Id = Session->Id;
    Frozen->Revision = (1ull << 63) | ++Backend->Generation;
    Frozen->Frozen = true;
    memcpy(Frozen->Name, Session->Name, sizeof(Frozen->Name));

    screen* Source = &Session->Screen;
    screen* Screen = &Frozen->Screen;
    Screen->Cols = Source->Cols;
    Screen->Rows = Source->Rows;
    Screen->HistorySequence = Source->HistorySequence;
    Screen->HistoryEpoch = Frozen->Revision;
    Screen->ScrollbackCap = Screen->ScrollbackCount = ((Source->Flags & SCREEN_IN_ALT_SCREEN) != 0) ? 0 : Source->ScrollbackCount;

    uint32_t Rows = Screen->ScrollbackCount + Screen->Rows;
    cells Cells = CellsAlloc(&Peer->SearchAlloc, (uint64_t)Rows * Screen->Cols);
    uint8_t* Wrapped = PUSH_ALLOC_UNINITIALIZED(&Peer->SearchAlloc, uint8_t, Rows);
    Peer->Search = PUSH_ALLOC(&Peer->SearchAlloc, backend_search, 1);
    Peer->Search->Text = PUSH_ALLOC_UNINITIALIZED(&Peer->SearchAlloc, uint8_t, SEARCH_CAPACITY);
    Peer->Search->FoldedText = PUSH_ALLOC_UNINITIALIZED(&Peer->SearchAlloc, uint8_t, SEARCH_CAPACITY);
    Peer->Search->Highlights = PUSH_ALLOC_UNINITIALIZED(&Peer->SearchAlloc, uint8_t, (Screen->Cols * (MAX_ROWS + 1) + 7) / 8);
    Screen->RowMap[0] = PUSH_ALLOC(&Peer->SearchAlloc, uint16_t, MAX_ROWS);
    uint32_t Total = Rows * Screen->Cols;
    Peer->Search->MatchesBits = PUSH_ALLOC_UNINITIALIZED(&Peer->SearchAlloc, uint8_t, (Total + 7) / 8);
    Peer->Search->MatchesBefore = PUSH_ALLOC_UNINITIALIZED(&Peer->SearchAlloc, uint32_t, (Total + SEARCH_BATCH_SIZE - 1) / SEARCH_BATCH_SIZE);

    for (uint32_t Row = 0; Row < Rows; ++Row) {
        cells From = ScreenLine(Source, Source->ScrollbackCount - Screen->ScrollbackCount + Row, Wrapped + Row);
        CellsCopy(CellsSlice(Cells, (uint64_t)Row * Screen->Cols, Screen->Cols), From);
    }

    Screen->Scrollback = Cells;
    Screen->ScrollbackWrapped = byteview{Wrapped, Screen->ScrollbackCount};
    Screen->Cells = CellsSlice(Cells, (uint64_t)Screen->ScrollbackCount * Screen->Cols, (uint64_t)Screen->Rows * Screen->Cols);
    Screen->ActiveWrapped = byteview{Wrapped + Screen->ScrollbackCount, Screen->Rows};

    for (uint32_t Row = 0; Row < Screen->Rows; ++Row)
        Screen->RowMap[0][Row] = (uint16_t)Row;

    Peer->Subscription.Anchor = view_anchor{Screen->HistorySequence, Screen->HistoryEpoch};
    Peer->ScrollOffset = Screen->ScrollbackCount;
    Peer->Flags |= BACKEND_CONNECTION_VIEW_CHANGED;
}

static void
ResizeFrozen(backend* Backend, backend_connection* Peer, uint32_t Rows)
{
    screen* Screen = &Peer->Frozen->Screen;
    uint32_t TotalRows = (uint32_t)(Screen->Scrollback.Size / Screen->Cols);
    Rows = MinU32(Rows, TotalRows);
    if (Screen->Rows == Rows)
        return;

    uint32_t Top = Screen->ScrollbackCount - MinU32(Peer->ScrollOffset, (uint32_t)Screen->ScrollbackCount);
    Screen->Rows = Rows;
    Screen->HistorySequence += TotalRows - Rows;
    Screen->HistorySequence -= Screen->ScrollbackCount;
    Screen->ScrollbackCap = Screen->ScrollbackCount = TotalRows - Rows;
    if (Peer->ScrollOffset)
        Peer->ScrollOffset = Screen->ScrollbackCount - MinU32(Top, (uint32_t)Screen->ScrollbackCount);

    Screen->ScrollbackWrapped.Size = Screen->ScrollbackCount;
    Screen->Cells = CellsSlice(Screen->Scrollback, (uint64_t)Screen->ScrollbackCount * Screen->Cols, (uint64_t)Rows * Screen->Cols);
    Screen->ActiveWrapped = byteview{Screen->ScrollbackWrapped.Data + Screen->ScrollbackCount, Rows};
    Peer->Frozen->Revision = (1ull << 63) | ++Backend->Generation;
    Screen->HistoryEpoch = Peer->Frozen->Revision;

    for (uint32_t Row = 0; Row < Rows; ++Row)
        Screen->RowMap[0][Row] = (uint16_t)Row;
}

static bool
FrozenMatch(screen* Screen, uint64_t First, byteview Text, uint64_t* Last)
{
    if (!Text.Size)
        return false;

    uint64_t Total = (uint64_t)(Screen->ScrollbackCount + Screen->Rows) * Screen->Cols;
    DASSERT(First < Total);
    if (Text.Data[0] < 0x80) {
        uint32_t Codepoint = Screen->Scrollback.Codepoints[First];
        if (Codepoint >= 'A' && Codepoint <= 'Z')
            Codepoint += 'a' - 'A';

        if (Codepoint != Text.Data[0])
            return false;
    }

    uint32_t Matched = 0;

    for (uint64_t At = First; At < Total; ++At) {
        decoded_cell Cell = CellUnpack(CellsGet(Screen->Scrollback, At));
        if (At == First && (Cell.Attrs & (Attr_Continuation | Attr_WrapPadding)))
            return false;

        if (!(Cell.Attrs & (Attr_Continuation | Attr_WrapPadding))) {
            uint32_t Codepoint = Cell.Codepoint;
            if (Codepoint >= 'A' && Codepoint <= 'Z')
                Codepoint += 'a' - 'A';

            uint8_t Bytes[4];
            uint32_t Size = Utf8(Codepoint, Bytes);

            for (uint32_t i = 0; i < Size; ++i) {
                if (Bytes[i] != Text.Data[Matched])
                    return false;

                if (++Matched == Text.Size) {
                    *Last = MinU64(At + ((Cell.Attrs & Attr_Wide) != 0), Total - 1);
                    return true;
                }
            }
        }

        if ((At + 1) % Screen->Cols == 0 && !Screen->ScrollbackWrapped.Data[At / Screen->Cols])
            return false;
    }

    return false;
}

static void
SetSearchText(backend_connection* Peer, byteview Text)
{
    backend_search* Search = Peer->Search;
    if (Search->Size == Text.Size && !memcmp(Search->Text, Text.Data, Text.Size))
        return;

    Search->Size = (uint32_t)Text.Size;
    memcpy(Search->Text, Text.Data, Text.Size);
    for (uint32_t i = 0; i < Text.Size; ++i) {
        uint8_t Byte = Text.Data[i];
        Search->FoldedText[i] = Byte >= 'A' && Byte <= 'Z' ? Byte + 'a' - 'A' : Byte;
    }

    Search->Scanned = Search->Matches = 0;
    Search->HighlightCount = Search->HighlightScanned = 0;
    Search->Found = false;
}

static uint32_t
SearchMatchIndex(backend_search* Search)
{
    if (!Search->Found || Search->First >= Search->Scanned)
        return 0;

    uint32_t Batch = (uint32_t)(Search->First / SEARCH_BATCH_SIZE);
    uint32_t Index = Search->MatchesBefore[Batch];
    for (uint32_t At = Batch * SEARCH_BATCH_SIZE; At <= Search->First; ++At)
        Index += (Search->MatchesBits[At / 8] >> (At % 8)) & 1;

    return Index;
}

static void
SearchFrozen(backend* Backend, backend_connection* Peer, request* Request)
{
    search_query Query{};
    memcpy(&Query, Request->Data, sizeof(Query));
    byteview Text{Request->Data + sizeof(Query), Request->Size - sizeof(Query)};
    bool Changed = Peer->Search->Revision != Query.Revision || Peer->Search->Size != Text.Size ||
                   memcmp(Peer->Search->Text, Text.Data, Text.Size);
    SetSearchText(Peer, Text);
    if (Changed) {
        Peer->Search->Scanned = Peer->Search->Matches = 0;
        Peer->Search->Revision = Query.Revision;
        Peer->Frozen->Revision = (1ull << 63) | ++Backend->Generation;
        Peer->Flags |= BACKEND_CONNECTION_VIEW_CHANGED;
    }

    screen* Screen = &Peer->Frozen->Screen;
    search_result Result{};
    Result.Total = (Screen->ScrollbackCount + Screen->Rows) * Screen->Cols;
    Result.Next = Query.Start % Result.Total;
    Result.Scanned = MinU32(Query.Scanned, Result.Total);
    uint32_t End = Result.Total;
    uint32_t CheckAt = Result.Scanned + SEARCH_TIME_CHECK_COUNT;
    uint64_t Deadline = GetMonoTimeMicros() + SEARCH_TIME_SLICE_US;

    if (!Text.Size)
        Result.Scanned = Result.Total;

    byteview Folded{Peer->Search->FoldedText, Peer->Search->Size};
    while (Result.Scanned < End) {
        uint32_t Boundary = Query.Backward ? Result.Next + 1 : Result.Total - Result.Next;
        uint32_t Count = MinU32(SEARCH_CANDIDATE_COUNT, MinU32(End - Result.Scanned, Boundary));
        uint32_t Base = Query.Backward ? Result.Next + 1 - Count : Result.Next;
        uint32_t Mask = SearchCandidates(Screen->Scrollback.Codepoints + Base, Count, Folded);
        uint32_t Consumed = Count;
        while (Mask) {
            uint32_t Bit = Query.Backward ? BitScanReverse32(Mask) : BitScanForward32(Mask);
            Mask &= ~(1u << Bit);
            uint64_t At = Base + Bit;
            if (FrozenMatch(Screen, At, Folded, &Result.Last)) {
                Result.First = At;
                Result.Found = 1;
                Consumed = Query.Backward ? Count - Bit : Bit + 1;
                break;
            }
        }

        Result.Scanned += Consumed;
        Result.Next = Query.Backward ? (Result.Next + Result.Total - Consumed) % Result.Total :
                                      (Result.Next + Consumed) % Result.Total;
        if (Result.Found)
            break;

        Result.Wrapped |= Count == Boundary;
        if (Result.Scanned >= CheckAt) {
            if (GetMonoTimeMicros() >= Deadline)
                break;

            CheckAt = Result.Scanned + SEARCH_TIME_CHECK_COUNT;
        }
    }

    if (Result.Found || Result.Scanned == Result.Total) {
        if (Peer->Search->Found != (Result.Found != 0) || Peer->Search->First != Result.First || Peer->Search->Last != Result.Last) {
            Peer->Frozen->Revision = (1ull << 63) | ++Backend->Generation;
            Peer->Flags |= BACKEND_CONNECTION_VIEW_CHANGED;
        }

        Peer->Search->Found = Result.Found != 0;
        Peer->Search->First = Result.First;
        Peer->Search->Last = Result.Last;
    }
    Result.Index = SearchMatchIndex(Peer->Search);

    Peer->CopyBytes = TermPushBody(&Peer->Reply, sizeof(Result));
    memcpy(Peer->CopyBytes, &Result, sizeof(Result));
    Peer->CopySize = sizeof(Result);
}

static void
SearchOverview(backend_connection* Peer, request* Request, response* Response)
{
    search_overview Result{};
    Result.Scanned = *(uint32_t*)Request->Data;
    screen* Screen = &Peer->Frozen->Screen;
    Result.Total = (Screen->ScrollbackCount + Screen->Rows) * Screen->Cols;
    if (Result.Scanned >= Result.Total) {
        Response->Status = StatusInvalid;
        Peer->CopySize = 0;
        return;
    }

    byteview Text{Request->Data + sizeof(Result.Scanned), Request->Size - sizeof(Result.Scanned)};
    SetSearchText(Peer, Text);
    backend_search* Search = Peer->Search;
    if (!Result.Scanned)
        Search->Scanned = Search->Matches = 0;

    if (Result.Scanned != Search->Scanned) {
        Response->Status = StatusInvalid;
        Peer->CopySize = 0;
        return;
    }

    uint32_t End = Result.Total;
    uint32_t CheckAt = Result.Scanned + SEARCH_TIME_CHECK_COUNT;
    uint64_t Deadline = GetMonoTimeMicros() + SEARCH_TIME_SLICE_US;

    byteview Folded{Search->FoldedText, Search->Size};
    while (Result.Scanned < End) {
        uint32_t Base = Result.Scanned;
        if (!(Base % SEARCH_BATCH_SIZE)) {
            memset(Search->MatchesBits + Base / 8, 0, (MinU32(SEARCH_BATCH_SIZE, End - Base) + 7) / 8);
            Search->MatchesBefore[Base / SEARCH_BATCH_SIZE] = Search->Matches + Result.Matches;
        }

        uint32_t Count = MinU32(SEARCH_CANDIDATE_COUNT, End - Base);
        uint32_t Mask = SearchCandidates(Screen->Scrollback.Codepoints + Base, Count, Folded);
        Result.Scanned += Count;
        while (Mask) {
            uint32_t At = Base + BitScanForward32(Mask);
            Mask &= Mask - 1;
            uint64_t Last;
            if (!FrozenMatch(Screen, At, Folded, &Last))
                continue;

            ++Result.Matches;
            Search->MatchesBits[At / 8] |= (uint8_t)(1u << (At % 8));
            uint32_t Row = At / Screen->Cols;
            uint32_t Rows = Result.Total / Screen->Cols;
            uint32_t Bin = (uint32_t)((2ull * Row + 1) * SEARCH_OVERVIEW_BINS / (2ull * Rows));
            Result.Bins[Bin / 8] |= (uint8_t)(1u << (Bin % 8));
        }

        if (Result.Scanned >= CheckAt) {
            if (GetMonoTimeMicros() >= Deadline)
                break;

            CheckAt = Result.Scanned + SEARCH_TIME_CHECK_COUNT;
        }
    }

    Search->Scanned = Result.Scanned;
    Search->Matches += Result.Matches;
    Result.Index = SearchMatchIndex(Search);

    Peer->CopyBytes = TermPushBody(&Peer->Reply, sizeof(Result));
    memcpy(Peer->CopyBytes, &Result, sizeof(Result));
    Peer->CopySize = sizeof(Result);
}

static bool
ScanSearchHighlights(backend_connection* Peer, uint64_t Start, uint32_t Count)
{
    backend_search* Search = Peer->Search;
    screen* Screen = &Peer->Frozen->Screen;
    if (Search->HighlightStart != Start || Search->HighlightCount != Count) {
        Search->HighlightStart = Start;
        Search->HighlightCount = Count;
        Search->HighlightScanned = 0;
        memset(Search->Highlights, 0, (Count + 7) / 8);
    }

    uint64_t Begin = Start - MinU64(Start, (uint64_t)SEARCH_LOOKBEHIND);
    uint32_t Candidates = (uint32_t)(Start + Count - Begin);
    uint32_t End = Candidates;
    uint32_t CheckAt = Search->HighlightScanned + SEARCH_TIME_CHECK_COUNT;
    uint64_t Deadline = GetMonoTimeMicros() + SEARCH_TIME_SLICE_US;
    byteview Text{Search->FoldedText, Search->Size};
    if (!Text.Size)
        Search->HighlightScanned = Candidates;

    while (Search->HighlightScanned < End) {
        uint64_t Base = Begin + Search->HighlightScanned;
        uint32_t Size = MinU32(SEARCH_CANDIDATE_COUNT, End - Search->HighlightScanned);
        uint32_t Mask = SearchCandidates(Screen->Scrollback.Codepoints + Base, Size, Text);
        Search->HighlightScanned += Size;
        while (Mask) {
            uint64_t First = Base + BitScanForward32(Mask);
            Mask &= Mask - 1;
            uint64_t Last;
            if (!FrozenMatch(Screen, First, Text, &Last) || Last < Start)
                continue;

            First = MaxU64(First, Start) - Start;
            Last = MinU64(Last, Start + Count - 1) - Start;
            for (uint64_t At = First; At <= Last; ++At)
                Search->Highlights[At / 8] |= (uint8_t)(1u << (At % 8));
        }

        if (Search->HighlightScanned >= CheckAt) {
            if (GetMonoTimeMicros() >= Deadline)
                break;

            CheckAt = Search->HighlightScanned + SEARCH_TIME_CHECK_COUNT;
        }
    }

    return Search->HighlightScanned == Candidates;
}
