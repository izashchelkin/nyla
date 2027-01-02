static uint32_t
SnapshotWrappedOffset(snapshot_header* Snapshot)
{
    return sizeof(snapshot_header) + Snapshot->SessionCount * sizeof(snapshot_session);
}

static uint32_t
SnapshotRowCount(snapshot_header* Snapshot)
{
    return Snapshot->Rows + (((Snapshot->Flags & SNAPSHOT_EXTRA_ROW) != 0) ? 1u : 0u);
}

static uint32_t
SnapshotCellsOffset(snapshot_header* Snapshot)
{
    return (SnapshotWrappedOffset(Snapshot) + SnapshotRowCount(Snapshot) + 7) & ~7u;
}

static uint32_t
SnapshotNamesOffset(snapshot_header* Snapshot)
{
    return SnapshotCellsOffset(Snapshot) + (uint32_t)Snapshot->Cols * SnapshotRowCount(Snapshot) * sizeof(snapshot_cell);
}

static snapshot_session*
SnapshotSessions(snapshot_header* Snapshot)
{
    return (snapshot_session*)((uint8_t*)Snapshot + sizeof(snapshot_header));
}

static uint8_t*
SnapshotWrapped(snapshot_header* Snapshot)
{
    return (uint8_t*)Snapshot + SnapshotWrappedOffset(Snapshot);
}

static snapshot_cell*
SnapshotCells(snapshot_header* Snapshot)
{
    return (snapshot_cell*)((uint8_t*)Snapshot + SnapshotCellsOffset(Snapshot));
}

static bool
HistoryViewMatches(snapshot_header* Snapshot, uint32_t SessionId, uint32_t Cols, uint32_t Rows,
                   uint64_t Epoch, uint64_t Sequence, uint32_t Offset)
{
    return SessionId && Snapshot->Generation && Snapshot->SessionId == SessionId &&
           Snapshot->Cols == Cols && Snapshot->Rows == Rows && !(Snapshot->Flags & SNAPSHOT_ALT_SCREEN) &&
           Snapshot->HistoryEpoch == Epoch && Offset >= SnapshotRowCount(Snapshot) && Snapshot->ScrollOffset >= SnapshotRowCount(Snapshot) &&
           Sequence >= Offset && Snapshot->HistorySequence >= Snapshot->ScrollOffset &&
           Sequence - Offset == Snapshot->HistorySequence - Snapshot->ScrollOffset;
}

static decoded_cell
SnapshotCell(snapshot_header* Snapshot, uint64_t Index)
{
    return CellUnpack(SnapshotCells(Snapshot)[Index]);
}

static bool
SnapshotValid(snapshot_header* Snapshot, uint64_t Size)
{
    uint32_t KnownFlags = SNAPSHOT_CURSOR_VISIBLE | SNAPSHOT_ALT_SCREEN | SNAPSHOT_APPLICATION_CURSOR |
                          SNAPSHOT_BRACKETED_PASTE | SNAPSHOT_FOCUS_REPORTING | SNAPSHOT_CHILD_EXITED | SNAPSHOT_FROZEN | SNAPSHOT_WIN32_INPUT | SNAPSHOT_EXTRA_ROW;

    if (Size < sizeof(snapshot_header) || Size > SNAPSHOT_CAPACITY)
        return false;

    if (Snapshot->Size != Size)
        return false;

    if (!Snapshot->Generation)
        return false;

    if (Snapshot->Theme >= THEME_COUNT)
        return false;

    if (Snapshot->Flags & ~KnownFlags)
        return false;

    if (!(Snapshot->Flags & SNAPSHOT_FROZEN) && Snapshot->SearchRevision)
        return false;

    if (Snapshot->Cols > MAX_COLS || Snapshot->Rows > MAX_ROWS)
        return false;

    if (Snapshot->SessionCount > MAX_SESSIONS)
        return false;

    if (Snapshot->NameSize >= SESSION_NAME_CAPACITY)
        return false;

    if ((Snapshot->Flags & SNAPSHOT_EXTRA_ROW) && (!Snapshot->ScrollOffset || (Snapshot->Flags & SNAPSHOT_ALT_SCREEN)))
        return false;

    if (Snapshot->ScrollOffset > Snapshot->ScrollbackRows)
        return false;

    if (Snapshot->MouseMode > 4 || Snapshot->MouseFormat > 3)
        return false;

    if (Snapshot->CursorStyle > 5)
        return false;

    if (Snapshot->SessionId) {
        if (!Snapshot->Cols || !Snapshot->Rows)
            return false;

        if (!Snapshot->SessionRevision)
            return false;

        if (Snapshot->CursorCol > Snapshot->Cols || Snapshot->CursorRow >= Snapshot->Rows)
            return false;

        if ((Snapshot->Flags & SNAPSHOT_ALT_SCREEN) && Snapshot->ScrollOffset)
            return false;
    } else {
        if (Snapshot->Cols || Snapshot->Rows)
            return false;

        if (Snapshot->CursorCol || Snapshot->CursorRow || Snapshot->CursorStyle)
            return false;

        if (Snapshot->MouseMode || Snapshot->MouseFormat)
            return false;

        if (Snapshot->Flags)
            return false;

        if (Snapshot->SessionRevision)
            return false;

        if (Snapshot->ScrollbackRows || Snapshot->ScrollOffset)
            return false;

        if (Snapshot->HistorySequence || Snapshot->HistoryEpoch)
            return false;

        if (Snapshot->NameOffset || Snapshot->NameSize)
            return false;
    }

    uint32_t At = SnapshotNamesOffset(Snapshot);
    if (At > Size)
        return false;

    snapshot_session* Sessions = SnapshotSessions(Snapshot);
    bool Found = false;

    for (uint32_t i = 0; i < Snapshot->SessionCount; ++i) {
        snapshot_session* Session = Sessions + i;
        if (!Session->Id)
            return false;

        if (i && Session->Id <= Sessions[i - 1].Id)
            return false;

        if (Session->NameSize >= SESSION_NAME_CAPACITY)
            return false;

        if (Session->NameOffset != At)
            return false;

        if (Session->NameSize > Size - At)
            return false;

        if (memchr((uint8_t*)Snapshot + At, 0, Session->NameSize))
            return false;

        if (Session->Id == Snapshot->SessionId) {
            if (Snapshot->NameOffset != At || Snapshot->NameSize != Session->NameSize)
                return false;

            if (Snapshot->Flags & SNAPSHOT_CHILD_EXITED)
                return false;

            Found = true;
        }

        At += Session->NameSize;
    }

    if (Snapshot->SessionId && !Found) {
        if (!(Snapshot->Flags & SNAPSHOT_CHILD_EXITED))
            return false;

        if (Snapshot->NameOffset != At)
            return false;

        if (Snapshot->NameSize > Size - At)
            return false;

        if (memchr((uint8_t*)Snapshot + At, 0, Snapshot->NameSize))
            return false;

        At += Snapshot->NameSize;
    }

    for (uint32_t Row = 0; Row < SnapshotRowCount(Snapshot); ++Row) {
        if (SnapshotWrapped(Snapshot)[Row] > 1)
            return false;
    }

    snapshot_cell* Cells = SnapshotCells(Snapshot);
    for (uint32_t i = 0; i < (uint32_t)Snapshot->Cols * SnapshotRowCount(Snapshot); ++i) {
        decoded_cell Cell = CellUnpack(Cells[i]);
        if (!CellColorValid(Cell.Fg) || !CellColorValid(Cell.Bg))
            return false;

        if (Cell.Codepoint > 0x10ffff || (Cell.Codepoint >= 0xd800 && Cell.Codepoint <= 0xdfff))
            return false;

        if (!(Cells[i].Attrs & CELL_PACKED_RGB_PAIR) && CellColors(Cells[i]) >> 35)
            return false;

        if (Cells[i].Attrs >> 10)
            return false;
    }

    return At == Size;
}

static request*
PushRequest(alloc* Alloc)
{
    request* Request = PUSH_ALLOC(Alloc, request, 1);
    Request->Data = PUSH_ALLOC(Alloc, uint8_t, INPUT_CAPACITY);

    return Request;
}

static void
TermBegin(term_command_buffer* Cmd)
{
    if (!Cmd->Region.Begin)
        Cmd->Region = AllocAlloc(MEMCHUNK_SIZE);

    RewindAlloc(&Cmd->Region);
    Cmd->Body = byteview{};
    Cmd->Shared = nullptr;
}

static request*
TermPushRequest(term_command_buffer* Cmd, request_operation Operation, uint32_t SessionId)
{
    TermBegin(Cmd);

    request* Request = PUSH_ALLOC(&Cmd->Region, request, 1);
    Request->Data = PUSH_ALLOC_UNINITIALIZED(&Cmd->Region, uint8_t, INPUT_CAPACITY);
    Request->Operation = Operation;
    Request->SessionId = SessionId;

    return Request;
}

static uint8_t*
TermPushBody(term_command_buffer* Cmd, uint32_t Size)
{
    TermBegin(Cmd);
    (void)PUSH_ALLOC_UNINITIALIZED(&Cmd->Region, response, 1);

    return PUSH_ALLOC_UNINITIALIZED(&Cmd->Region, uint8_t, Size);
}

static void
TermPushReply(term_command_buffer* Cmd, response* Response, uint32_t Size, shared_memchunk* Shared)
{
    if (!Size)
        TermPushBody(Cmd, 0);

    DASSERT(Cmd->Region.At >= Cmd->Region.Begin + sizeof(response) + Size);
    *(response*)Cmd->Region.Begin = *Response;
    Cmd->Body = byteview{Cmd->Region.Begin + sizeof(response), Size};
    Cmd->Shared = Shared;
}

static uint32_t
TermCommandSize(term_command_buffer* Cmd)
{
    return REQUEST_HEADER_SIZE + (uint32_t)Cmd->Body.Size;
}

static byteview
TermCommandBytes(term_command_buffer* Cmd, uint32_t Sent)
{
    if (Sent < REQUEST_HEADER_SIZE)
        return byteview{Cmd->Region.Begin + Sent, REQUEST_HEADER_SIZE - Sent};

    uint32_t Offset = Sent - REQUEST_HEADER_SIZE;
    DASSERT(Offset < Cmd->Body.Size);

    return byteview{Cmd->Body.Data + Offset, Cmd->Body.Size - Offset};
}

static bool
RequestValid(request* Request)
{
    if (Request->Size > INPUT_CAPACITY)
        return false;

    switch (Request->Operation) {
    case RequestSnapshot: {
        return !Request->Size || Request->Size == sizeof(view_anchor);
    } break;

    case RequestCopySelection: {
        return Request->Size == sizeof(copy_range);
    } break;

    case RequestSearch: {
        if (Request->Size < sizeof(search_query) || Request->Size > sizeof(search_query) + SEARCH_CAPACITY)
            return false;

        search_query Query{};
        memcpy(&Query, Request->Data, sizeof(Query));

        return Query.Backward <= 1;
    } break;

    case RequestSearchOverview: {
        if (Request->Size <= sizeof(uint32_t) || Request->Size > sizeof(uint32_t) + SEARCH_CAPACITY)
            return false;

        uint32_t Scanned = *(uint32_t*)Request->Data;

        return Scanned <= MAX_COLS * (MAX_HISTORY_ROWS + MAX_ROWS);
    } break;

    case RequestSubscribe: {
        if (Request->Size != sizeof(snapshot_subscription))
            return false;

        snapshot_subscription Subscription{};
        memcpy(&Subscription, Request->Data, sizeof(Subscription));

        return Subscription.Interval && Subscription.Interval <= 1000000;
    } break;

    case RequestAckSnapshot: {
        return Request->Size == sizeof(uint64_t);
    } break;

    case RequestInput:
    case RequestCreateSession: {
        return true;
    } break;

    case RequestResize:
    case RequestStop:
    case RequestSelectSession:
    case RequestKillSession:
    case RequestKeepalive: {
        return !Request->Size;
    } break;

    case RequestSearchBegin:
    case RequestSearchEnd:
    case RequestForegroundPid:
    case RequestPalette: {
        return !Request->Size;
    } break;

    default: {
        return false;
    } break;
    }
}

static bool
SnapshotResponseValid(response* Response)
{
    return (Response->Status == StatusOk || Response->Status == StatusSnapshotReady) &&
           Response->Generation && Response->PayloadSize >= sizeof(snapshot_header) && Response->PayloadSize <= SNAPSHOT_CAPACITY &&
           Response->SnapshotSlot && Response->SnapshotSlot <= MAX_SNAPSHOTS && !Response->SessionId;
}

static bool
ResponseValid(request* Request, response* Response)
{
    if (Response->Status > StatusSizeMismatch)
        return false;

    if (Response->Status != StatusOk)
        return !Response->Generation && !Response->PayloadSize && !Response->SnapshotSlot && !Response->SessionId;

    switch (Request->Operation) {
    case RequestSnapshot: {
        return SnapshotResponseValid(Response);
    } break;

    case RequestCopySelection: {
        return !Response->Generation && !Response->SnapshotSlot && !Response->SessionId && Response->PayloadSize <= MAX_COPY_SIZE;
    } break;

    case RequestSearch: {
        return !Response->Generation && !Response->SnapshotSlot && !Response->SessionId && Response->PayloadSize == sizeof(search_result);
    } break;

    case RequestSearchOverview: {
        return !Response->Generation && !Response->SnapshotSlot && !Response->SessionId && Response->PayloadSize == sizeof(search_overview);
    } break;

    case RequestForegroundPid: {
        return !Response->Generation && !Response->SnapshotSlot && !Response->SessionId && Response->PayloadSize == sizeof(uint32_t);
    } break;

    case RequestPalette: {
        return !Response->Generation && !Response->SnapshotSlot && !Response->SessionId &&
               Response->PayloadSize == sizeof(uint32_t) * (1 + CELL_COLOR_COUNT);
    } break;

    case RequestCreateSession: {
        return Response->SessionId && !Response->Generation && !Response->PayloadSize && !Response->SnapshotSlot;
    } break;

    case RequestInput:
    case RequestResize:
    case RequestStop:
    case RequestSelectSession:
    case RequestKillSession:
    case RequestSubscribe:
    case RequestAckSnapshot:
    case RequestKeepalive: {
        return !Response->Generation && !Response->PayloadSize && !Response->SnapshotSlot && !Response->SessionId;
    } break;

    case RequestSearchBegin:
    case RequestSearchEnd: {
        return !Response->Generation && !Response->PayloadSize && !Response->SnapshotSlot && !Response->SessionId;
    } break;

    default: {
        return false;
    } break;
    }
}
