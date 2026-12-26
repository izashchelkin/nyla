static void
ReleaseSnapshot(backend* Backend, uint32_t Slot)
{
    if (Slot) {
        DASSERT(Slot <= COUNT(Backend->Snapshots) && Backend->Snapshots[Slot - 1].References);

        backend_snapshot* Snapshot = Backend->Snapshots + Slot - 1;
        if (--Snapshot->References || !Snapshot->Retired)
            return;

        CloseSharedMemChunk(&Snapshot->Shared);
        *Snapshot = backend_snapshot{};

        for (uint32_t i = 0; i < COUNT(Backend->Peers); ++i)
            Backend->Peers[i].MappedSnapshots &= ~(1ull << (Slot - 1));
    }
}

static bool
CreateSnapshot(backend_snapshot* Slot)
{
    if (Slot->Shared.Data)
        return true;

    if (!CreateSharedMemChunk(&Slot->Shared, SNAPSHOT_CAPACITY))
        return false;

    if (!CommitSharedMemChunk(&Slot->Shared, sizeof(snapshot_header))) {
        CloseSharedMemChunk(&Slot->Shared);

        return false;
    }

    return true;
}

static void
PlanSnapshot(backend* Backend, backend_session* Session, uint32_t Offset, snapshot_plan* Plan)
{
    memset(Plan, 0, sizeof(*Plan));
    snapshot_header* Header = &Plan->Header;
    Header->Theme = (uint8_t)Backend->Theme;

    for (uint32_t i = 0; i < COUNT(Backend->Sessions); ++i) {
        backend_session* Item = Backend->Sessions[i];
        if (!Item || !Item->Id || Item->Pty.Eof)
            continue;

        uint32_t At = Header->SessionCount++;

        while (At && Plan->Sessions[At - 1]->Id > Item->Id) {
            Plan->Sessions[At] = Plan->Sessions[At - 1];
            --At;
        }

        Plan->Sessions[At] = Item;
    }

    if (Session) {
        screen* Screen = &Session->Screen;
        Header->SessionId = Session->Id;
        Header->SessionRevision = Session->Revision;
        Header->Cols = Screen->Cols;
        Header->Rows = Screen->Rows;
        Header->CursorCol = Screen->CursorCol;
        Header->CursorRow = Screen->CursorRow;
        Header->CursorStyle = Screen->CursorStyle;
        Header->Flags = (((Screen->Flags & SCREEN_CURSOR_VISIBLE) != 0) ? SNAPSHOT_CURSOR_VISIBLE : 0u) |
                        (((Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0) ? SNAPSHOT_ALT_SCREEN : 0u) |
                        (((Screen->Flags & SCREEN_APPLICATION_CURSOR_KEYS) != 0) ? SNAPSHOT_APPLICATION_CURSOR : 0u) |
                        (((Screen->Flags & SCREEN_BRACKETED_PASTE) != 0) ? SNAPSHOT_BRACKETED_PASTE : 0u) |
                        (((Screen->Flags & SCREEN_FOCUS_REPORTING) != 0) ? SNAPSHOT_FOCUS_REPORTING : 0u) |
                        (((Screen->Flags & SCREEN_WIN32_INPUT) != 0) ? SNAPSHOT_WIN32_INPUT : 0u) |
                        (Session->Pty.Eof ? SNAPSHOT_CHILD_EXITED : 0u) |
                        (Session->Frozen ? SNAPSHOT_FROZEN : 0u);

        Header->MouseMode = Screen->MouseMode;
        Header->MouseFormat = Screen->MouseFormat;
        Header->ScrollbackRows = Screen->ScrollbackCount;
        Header->ScrollOffset = ((Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0) ? 0 : MinU32(Offset, (uint32_t)Screen->ScrollbackCount);
        if (Header->ScrollOffset)
            Header->Flags |= SNAPSHOT_EXTRA_ROW;

        Header->HistorySequence = Screen->HistorySequence;
        Header->HistoryEpoch = Screen->HistoryEpoch;
        Header->NameSize = (uint16_t)strlen(Session->Name);
    }

    uint32_t At = SnapshotNamesOffset(Header);
    bool Found = false;

    for (uint32_t i = 0; i < Header->SessionCount; ++i) {
        if (Session && Plan->Sessions[i]->Id == Session->Id) {
            Header->NameOffset = At;
            Header->NameSize = (uint16_t)strlen(Plan->Sessions[i]->Name);
            Found = true;
        }

        At += (uint32_t)strlen(Plan->Sessions[i]->Name);
    }

    if (Session && !Found) {
        Header->Flags |= SNAPSHOT_CHILD_EXITED;
        Header->NameOffset = At;
        At += Header->NameSize;
    }

    Header->Size = At;
    DASSERT(At <= SNAPSHOT_CAPACITY);
}

static uint32_t
PublishSnapshot(backend* Backend, snapshot_header* Snapshot, backend_session* Session, snapshot_plan* Plan)
{
    snapshot_header* Header = &Plan->Header;
    screen* Screen = Session ? &Session->Screen : nullptr;
    bool KeepCells = Screen && !Session->Frozen && Snapshot->SessionCount == Header->SessionCount &&
                     HistoryViewMatches(Snapshot, Session->Id, Screen->Cols, Screen->Rows,
                                        Screen->HistoryEpoch, Screen->HistorySequence, Header->ScrollOffset);

    *Snapshot = *Header;

    snapshot_session* Sessions = SnapshotSessions(Snapshot);
    uint32_t At = SnapshotNamesOffset(Snapshot);

    for (uint32_t i = 0; i < Header->SessionCount; ++i) {
        backend_session* Item = Plan->Sessions[i];
        uint32_t Size = (uint32_t)strlen(Item->Name);
        Sessions[i] = snapshot_session{Item->Id, Item->Pid, At, Size};
        memcpy((uint8_t*)Snapshot + At, Item->Name, Size);
        At += Size;
    }

    if (Snapshot->NameOffset == At && Snapshot->NameSize)
        memcpy((uint8_t*)Snapshot + At, Session->Name, Snapshot->NameSize);

    for (uint32_t Row = 0; !KeepCells && Row < SnapshotRowCount(Header); ++Row) {
        uint32_t Line = Screen->ScrollbackCount - Header->ScrollOffset + Row;
        cells Source = ScreenLine(Screen, Line, SnapshotWrapped(Snapshot) + Row);

        snapshot_cell* Dest = SnapshotCells(Snapshot) + Row * Screen->Cols;
        for (uint32_t Col = 0; Col < Screen->Cols; ++Col)
            Dest[Col] = CellsGet(Source, Col);
    }

    if (Plan->Search) {
        backend_search* Search = Plan->Search;
        uint64_t Start = (uint64_t)(Header->ScrollbackRows - Header->ScrollOffset) * Header->Cols;
        for (uint32_t i = 0; i < (uint32_t)Header->Cols * SnapshotRowCount(Header); ++i) {
            if (!(Search->Highlights[i / 8] & (1u << (i % 8))))
                continue;

            decoded_cell Cell = SnapshotCell(Snapshot, i);
            Cell.Bg = Search->Found && Start + i >= Search->First && Start + i <= Search->Last ? CELL_SEARCH_CURRENT_BG : CELL_SEARCH_BG;
            Cell.Fg = Cell.Bg == CELL_SEARCH_CURRENT_BG ? CELL_DEFAULT_BG : CELL_DEFAULT_FG;
            Cell.Attrs &= ~Attr_Reverse;
            SnapshotCells(Snapshot)[i] = CellPack(Cell);
        }
    }

    AtomicStore64(&Snapshot->Generation, Backend->Generation);

    return KeepCells || !Screen ? 0 : Screen->Cols * SnapshotRowCount(Header) * sizeof(snapshot_cell);
}

static bool
AcquireSnapshot(backend* Backend, backend_connection* Peer, backend_session* Session, uint32_t Offset, response* Response)
{
    uint32_t Slot = 0, Available = 0;

    for (uint32_t i = 0; i < COUNT(Backend->Snapshots); ++i) {
        backend_snapshot* Item = Backend->Snapshots + i;
        snapshot_header* Snapshot = (snapshot_header*)Item->Shared.Data;
        if (Snapshot && !Item->Retired && Snapshot->Theme == Backend->Theme && Item->SessionListRevision == Backend->SessionListRevision &&
            Snapshot->SessionRevision == (Session ? Session->Revision : 0) &&
            Snapshot->SessionId == (Session ? Session->Id : 0) && Snapshot->ScrollOffset == Offset) {
            Slot = i + 1;
            break;
        }

        if (!Item->References && (!Available || (!Backend->Snapshots[Available - 1].Shared.Data && Snapshot)))
            Available = i + 1;
    }

    if (!Slot) {
#ifndef NDEBUG
        DASSERT(Available);
#endif

        if (!Available)
            return false;

        if (!CreateSnapshot(Backend->Snapshots + Available - 1))
            return false;

        Slot = Available;

        uint8_t* Mark = Backend->Scratch.At;
        snapshot_plan* Plan = PUSH_ALLOC(&Backend->Scratch, snapshot_plan, 1);
        PlanSnapshot(Backend, Session, Offset, Plan);
        if (Session && Session->Frozen) {
            Plan->Header.SearchRevision = Peer->Search->Revision;
            Plan->Search = Peer->Search;
        }

        backend_snapshot* Item = Backend->Snapshots + Slot - 1;
        if (!CommitSharedMemChunk(&Item->Shared, Plan->Header.Size)) {
            Backend->Scratch.At = Mark;
            return false;
        }

        PublishSnapshot(Backend, (snapshot_header*)Item->Shared.Writable, Session, Plan);
        Backend->Scratch.At = Mark;
        Backend->Snapshots[Slot - 1].SessionListRevision = Backend->SessionListRevision;
    }

    ++Backend->Snapshots[Slot - 1].References;
    Peer->PreviousSnapshotSlot = Peer->SnapshotSlot;
    Peer->SnapshotSlot = Slot;

    snapshot_header* Snapshot = (snapshot_header*)Backend->Snapshots[Slot - 1].Shared.Data;
    Response->Generation = AtomicLoad64(&Snapshot->Generation);
    Response->PayloadSize = Snapshot->Size;
    Response->SnapshotSlot = Slot;

    return true;
}
