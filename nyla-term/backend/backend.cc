static void
InitBackend(backend* Backend)
{
    memset(Backend, 0, sizeof(*Backend));
    InitBackendTransport(&Backend->Transport);
    Backend->Generation = Backend->SessionListRevision = Backend->NextSessionId = 1;
}

static void
SessionListChanged(backend* Backend)
{
    ++Backend->Generation;
    ++Backend->SessionListRevision;
}

static backend_session*
FindSession(backend* Backend, uint32_t Id)
{
    for (uint32_t i = 0; Id && i < COUNT(Backend->Sessions); ++i) {
        if (Backend->Sessions[i] && Backend->Sessions[i]->Id == Id)
            return Backend->Sessions[i];
    }

    return nullptr;
}

static void
ReleaseSession(backend* Backend, backend_session* Session)
{
    PtyClose(&Session->Pty);
    ScreenFree(&Session->Screen);
    Session->Id = 0;
    SessionListChanged(Backend);
}

static backend_session*
NewSession(backend* Backend, uint32_t Cols, uint32_t Rows, const char* Command)
{
    if (!Cols || Cols > MAX_COLS)
        return nullptr;

    if (!Rows || Rows > MAX_ROWS)
        return nullptr;

    if (!Backend->NextSessionId)
        return nullptr;

    for (uint32_t i = 0; i < COUNT(Backend->Sessions); ++i) {
        backend_session* Session = Backend->Sessions[i];
        if (Session && Session->Id && !Session->Pty.Eof)
            continue;

        if (!Session) {
            if (!Backend->PtyAlloc.Begin)
                Backend->PtyAlloc = AllocAlloc(MEMCHUNK_SIZE);

            Session = PUSH_ALLOC(&PermanentAlloc, backend_session, 1);
            InitPty(&Session->Pty);
            Session->Pty.Pending = PUSH_ALLOC_UNINITIALIZED(&Backend->PtyAlloc, uint8_t, PTY_QUEUE_CAPACITY);
            Backend->Sessions[i] = Session;
        } else if (Session->Id) {
            ReleaseSession(Backend, Session);
        }

        PtyBindWork(&Session->Pty, &Backend->Transport, i);
        ScreenInit(&Session->Screen, Cols, Rows, MAX_HISTORY_ROWS, Backend->Palette);
        if (!PtyOpen(&Session->Pty, &Backend->Scratch, Cols, Rows, Command)) {
            ScreenFree(&Session->Screen);

            return nullptr;
        }

        PtyDefaultName(Session->Name, sizeof(Session->Name));
        Session->Id = Backend->NextSessionId++;
        Session->Revision = 1;
        SessionListChanged(Backend);

        return Session;
    }

    return nullptr;
}

static void
ReleaseConnection(backend* Backend, backend_connection* Peer)
{
    ReleaseSnapshot(Backend, Peer->SnapshotSlot);
    ReleaseSnapshot(Backend, Peer->PreviousSnapshotSlot);

    ReleaseSearch(Peer);

    alloc Region = Peer->Reply.Region;
    *Peer = backend_connection{};
    Peer->Reply.Region = Region;
}

static uint64_t
BackendConnectionDeadline(backend_connection* Peer)
{
    return ((Peer->Flags & BACKEND_CONNECTION_SUBSCRIBED) != 0) ? Peer->LastRequestAt + KEEPALIVE_TIMEOUT_US : UINT64_MAX;
}

static bool
ExpireConnection(backend* Backend, uint32_t Index, uint64_t Now)
{
    backend_connection* Peer = Backend->Peers + Index;
    if (Now < BackendConnectionDeadline(Peer))
        return false;

    DisconnectBackendChannel(Backend->Transport.Channels + Index);

    if (Peer->SnapshotSlot)
        Backend->Snapshots[Peer->SnapshotSlot - 1].Retired = true;

    ReleaseConnection(Backend, Peer);

    return true;
}

static bool
CopySelectionRange(backend_session* Session, backend_connection* Peer, copy_range* Range)
{
    screen* Screen = &Session->Screen;
    DASSERT(Screen->HistorySequence >= Screen->ScrollbackCount);

    uint32_t History = ((Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0) ? 0 : Screen->ScrollbackCount;
    uint64_t Oldest = Screen->HistorySequence - History;

    if (Range->HistoryEpoch != Screen->HistoryEpoch)
        return false;

    if (Range->FirstRow < Oldest || Range->LastRow - Oldest >= History + Screen->Rows)
        return false;

    if (Range->FirstCol >= Screen->Cols || Range->LastCol >= Screen->Cols)
        return false;

    if (Range->FirstRow > Range->LastRow || (Range->FirstRow == Range->LastRow && Range->FirstCol > Range->LastCol))
        return false;

    Peer->CopyBytes = TermPushBody(&Peer->Reply, MAX_COPY_SIZE);
    text_writer Writer{Peer->CopyBytes, MAX_COPY_SIZE, 0, 0, 0};

    for (uint64_t Row = Range->FirstRow; Row <= Range->LastRow; ++Row) {
        uint8_t Wrapped;
        cells Line = ScreenLine(Screen, Screen->ScrollbackCount - History + (uint32_t)(Row - Oldest), &Wrapped);
        uint32_t FirstCol = Row == Range->FirstRow ? Range->FirstCol : 0;
        uint32_t LastCol = Row == Range->LastRow ? Range->LastCol : Screen->Cols - 1;

        for (uint32_t Col = FirstCol; Col <= LastCol; ++Col) {
            decoded_cell Decoded = CellUnpack(CellsGet(Line, Col));
            bool Newline = Col + 1 == Screen->Cols && Row < Range->LastRow && !Wrapped;
            if (!TextCell(&Writer, Decoded.Codepoint, Decoded.Attrs, Newline))
                return false;
        }
    }

    Peer->CopySize = Writer.Trimmed;

    return true;
}

static void
BackendLoadTheme(backend* Backend)
{
    uint32_t Theme = Backend->SettingsDirectory[0] ? ThemeSetting(Backend->SettingsDirectory) : 0;
    if (Theme == Backend->Theme && Backend->ThemeLoaded)
        return;

    uint32_t Palette[CELL_COLOR_COUNT];
    bool Loaded = ThemeLoad(&Backend->Scratch, Palette, Theme);
    if (!Loaded && (Backend->ThemeLoaded || Theme == Backend->Theme))
        return;

    if (!Loaded)
        InitPalette(Palette);

    memcpy(Backend->Palette, Palette, sizeof(Palette));
    Backend->Theme = Theme;
    Backend->ThemeLoaded = Loaded;

    ++Backend->Generation;
    for (uint32_t i = 0; i < COUNT(Backend->Peers); ++i)
        Backend->Peers[i].Flags |= BACKEND_CONNECTION_VIEW_CHANGED;
}

static void
Dispatch(backend* Backend, backend_connection* Peer, request* Request, response* Response)
{
    ReleaseSnapshot(Backend, Peer->PreviousSnapshotSlot);
    Peer->PreviousSnapshotSlot = 0;
    *Response = response{};
    Peer->CopySize = 0;

    if (!RequestValid(Request)) {
        Response->Status = StatusInvalid;
        return;
    }

    Peer->LastRequestAt = GetMonoTimeMicros();

    backend_session* Session = FindSession(Backend, Request->SessionId ? Request->SessionId : Peer->SessionId);

    switch (Request->Operation) {
    case RequestKeepalive: {
    } break;

    case RequestSearchBegin: {
        if (!(Peer->Flags & BACKEND_CONNECTION_SUBSCRIBED) || !Session || Session->Id != Peer->SessionId) {
            Response->Status = StatusExited;
            break;
        }

        CaptureSearch(Backend, Peer, Session);
    } break;

    case RequestSearch:
    case RequestSearchOverview: {
        if (!Peer->Frozen || Peer->Frozen->Id != Request->SessionId) {
            Response->Status = StatusExited;
            break;
        }

        if (Request->Operation == RequestSearch) {
            SearchFrozen(Backend, Peer, Request);
        } else {
            SearchOverview(Peer, Request, Response);
        }

        Response->PayloadSize = Peer->CopySize;
    } break;

    case RequestSearchEnd: {
        ReleaseSearch(Peer);
        Peer->Flags |= BACKEND_CONNECTION_VIEW_CHANGED;
    } break;

    case RequestSnapshot: {
        if (Peer->Flags & BACKEND_CONNECTION_SUBSCRIBED) {
            Response->Status = StatusInvalid;
            break;
        }

        Session = FindSession(Backend, Peer->SessionId);

        uint64_t AnchoredOffset = Request->ScrollOffset;
        if (Session && AnchoredOffset && Request->Size == sizeof(view_anchor)) {
            view_anchor Anchor{};
            memcpy(&Anchor, Request->Data, sizeof(Anchor));

            if (Anchor.HistoryEpoch == Session->Screen.HistoryEpoch && Anchor.HistorySequence <= Session->Screen.HistorySequence)
                AnchoredOffset += Session->Screen.HistorySequence - Anchor.HistorySequence;
        }

        uint32_t Offset = Session && !(Session->Screen.Flags & SCREEN_IN_ALT_SCREEN) ? (uint32_t)MinU64(AnchoredOffset, (uint64_t)Session->Screen.ScrollbackCount) : 0;
        if (!AcquireSnapshot(Backend, Peer, Session, Offset, Response))
            Response->Status = StatusFailed;
    } break;

    case RequestSubscribe: {
        if (!(Peer->Flags & BACKEND_CONNECTION_SUBSCRIBED)) {
            ReleaseSnapshot(Backend, Peer->SnapshotSlot);
            Peer->SnapshotSlot = 0;
        }

        memcpy(&Peer->Subscription, Request->Data, sizeof(Peer->Subscription));
        Peer->ScrollOffset = Request->ScrollOffset;
        if (Peer->Frozen && Request->Rows && Request->Rows <= MAX_ROWS)
            ResizeFrozen(Backend, Peer, Request->Rows);

        Peer->Flags |= BACKEND_CONNECTION_SUBSCRIBED | BACKEND_CONNECTION_VIEW_CHANGED;
    } break;

    case RequestAckSnapshot: {
        uint64_t Generation = *(uint64_t*)Request->Data;

        if (!(Peer->Flags & BACKEND_CONNECTION_SUBSCRIBED) || !Peer->SnapshotSlot ||
            ((snapshot_header*)Backend->Snapshots[Peer->SnapshotSlot - 1].Shared.Data)->Generation != Generation) {
            Response->Status = StatusInvalid;
            break;
        }

        ReleaseSnapshot(Backend, Peer->SnapshotSlot);
        Peer->SnapshotSlot = 0;
        Peer->SnapshotAckAt = Peer->LastRequestAt;
    } break;

    case RequestInput: {
        if (!Session || Session->Pty.Eof)
            Response->Status = StatusExited;
        else if ((Request->Cols && Request->Cols != Session->Screen.Cols) || (Request->Rows && Request->Rows != Session->Screen.Rows))
            Response->Status = StatusSizeMismatch;
        else if (!PtyQueue(&Session->Pty, byteview{Request->Data, Request->Size}))
            Response->Status = StatusBusy;
        else if (Request->Size)
            Peer->Flags |= BACKEND_CONNECTION_INPUT_PENDING;
    } break;

    case RequestResize: {
        if (!Session) {
            Response->Status = StatusExited;
            break;
        }

        if (Session->Pty.Eof) {
            Response->Status = StatusExited;
            break;
        }

        if (!Request->Cols || Request->Cols > MAX_COLS) {
            Response->Status = StatusInvalid;
            break;
        }

        if (!Request->Rows || Request->Rows > MAX_ROWS) {
            Response->Status = StatusInvalid;
            break;
        }

        if (Request->Cols != Session->Screen.Cols || Request->Rows != Session->Screen.Rows) {
            ScreenResize(&Session->Screen, &Backend->Scratch, Request->Cols, Request->Rows);
            PtyResize(&Session->Pty, Request->Cols, Request->Rows);
            ++Session->Revision;
            SessionListChanged(Backend);
        }
    } break;

    case RequestCreateSession: {
        if (Request->Size && memchr(Request->Data, 0, Request->Size)) {
            Response->Status = StatusInvalid;
            break;
        }

        uint8_t* Mark = Backend->Scratch.At;
        char* Command = PUSH_ALLOC_UNINITIALIZED(&Backend->Scratch, char, Request->Size + 1);
        memcpy(Command, Request->Data, Request->Size);
        Command[Request->Size] = 0;
        Session = NewSession(Backend, Request->Cols, Request->Rows, Request->Size ? Command : nullptr);
        Backend->Scratch.At = Mark;

        if (Session) {
            Peer->SessionId = Session->Id;
            Response->SessionId = Session->Id;
        } else {
            Response->Status = StatusFailed;
        }
    } break;

    case RequestSelectSession: {
        ReleaseSearch(Peer);
        Session = FindSession(Backend, Request->SessionId);
        if (Request->SessionId && (!Session || Session->Pty.Eof))
            Response->Status = StatusExited;
        else
            Peer->SessionId = Request->SessionId;
    } break;

    case RequestKillSession: {
        if (Session)
            ReleaseSession(Backend, Session);
        else
            Response->Status = StatusExited;
    } break;

    case RequestCopySelection: {
        copy_range Range{};
        memcpy(&Range, Request->Data, sizeof(Range));

        if (Peer->Frozen && Peer->Frozen->Id == Request->SessionId)
            Session = Peer->Frozen;

        if (!Session || !CopySelectionRange(Session, Peer, &Range))
            Response->Status = StatusExited;
        else
            Response->PayloadSize = Peer->CopySize;
    } break;

    case RequestForegroundPid: {
        uint32_t Pid = Session && !Session->Pty.Eof ? PtyForegroundPid(&Session->Pty) : 0;
        if (!Pid) {
            Response->Status = StatusExited;
            break;
        }

        Peer->CopyBytes = TermPushBody(&Peer->Reply, sizeof(Pid));
        *(uint32_t*)Peer->CopyBytes = Pid;
        Peer->CopySize = sizeof(Pid);
        Response->PayloadSize = sizeof(Pid);
    } break;

    case RequestStop: {
        Peer->Flags |= BACKEND_CONNECTION_STOP;
    } break;

    case RequestPalette: {
        BackendLoadTheme(Backend);
        Peer->CopyBytes = TermPushBody(&Peer->Reply, PALETTE_PAYLOAD_SIZE);
        *(uint32_t*)Peer->CopyBytes = Backend->Theme;
        memcpy(Peer->CopyBytes + sizeof(Backend->Theme), Backend->Palette, sizeof(Backend->Palette));
        Peer->CopySize = PALETTE_PAYLOAD_SIZE;
        Response->PayloadSize = PALETTE_PAYLOAD_SIZE;
    } break;

    default: {
        Response->Status = StatusInvalid;
    } break;
    }
}

static uint32_t
SubscriptionOffset(backend_connection* Peer, backend_session* Session)
{
    if (!Session || ((Session->Screen.Flags & SCREEN_IN_ALT_SCREEN) != 0))
        return 0;

    uint64_t Offset = Peer->ScrollOffset;
    view_anchor* Anchor = &Peer->Subscription.Anchor;
    if (Offset && Anchor->HistoryEpoch == Session->Screen.HistoryEpoch &&
        Anchor->HistorySequence <= Session->Screen.HistorySequence)
        Offset += Session->Screen.HistorySequence - Anchor->HistorySequence;

    return (uint32_t)MinU64(Offset, (uint64_t)Session->Screen.ScrollbackCount);
}

static uint64_t
SnapshotDeadline(backend* Backend, backend_connection* Peer)
{
    if (!(Peer->Flags & BACKEND_CONNECTION_SUBSCRIBED) || Peer->SnapshotSlot)
        return UINT64_MAX;

    uint64_t Earliest = MaxU64(Peer->SnapshotAt ? Peer->SnapshotAt + Peer->Subscription.Interval : 0,
                               Peer->SnapshotAckAt ? Peer->SnapshotAckAt + Peer->Subscription.Interval / 4 : 0);
    if (Peer->Search && Peer->Search->HighlightScanned < Peer->Search->HighlightCount +
        MinU64(Peer->Search->HighlightStart, (uint64_t)SEARCH_LOOKBEHIND))
        return Earliest;

    backend_session* Session = Peer->Frozen ? Peer->Frozen : FindSession(Backend, Peer->SessionId);
    if (!(Peer->Flags & BACKEND_CONNECTION_VIEW_CHANGED) && Peer->PublishedListRevision == Backend->SessionListRevision &&
        Peer->PublishedSession == (Session ? Session->Id : 0) &&
        Peer->PublishedRevision == (Session ? Session->Revision : 0) &&
        Peer->PublishedOffset == SubscriptionOffset(Peer, Session))
        return UINT64_MAX;

    return (Peer->Flags & BACKEND_CONNECTION_INPUT_PENDING) ? 0 : Earliest;
}

static bool
NotifySnapshot(backend* Backend, backend_connection* Peer, uint64_t Now, response* Response)
{
    if (SnapshotDeadline(Backend, Peer) > Now)
        return false;

    backend_session* Session = Peer->Frozen ? Peer->Frozen : FindSession(Backend, Peer->SessionId);
    uint32_t Offset = SubscriptionOffset(Peer, Session);
    if (Peer->Frozen) {
        screen* Screen = &Peer->Frozen->Screen;
        uint64_t Start = (uint64_t)(Screen->ScrollbackCount - Offset) * Screen->Cols;
        if (!ScanSearchHighlights(Peer, Start, Screen->Cols * (Screen->Rows + (Offset ? 1u : 0u))))
            return false;
    }

    if (!AcquireSnapshot(Backend, Peer, Session, Offset, Response)) {
        Response->Status = StatusFailed;
        return false;
    }

    Response->Status = StatusSnapshotReady;
    Peer->SnapshotAt = Now;
    Peer->PublishedListRevision = Backend->SessionListRevision;
    Peer->PublishedSession = Session ? Session->Id : 0;
    Peer->PublishedRevision = Session ? Session->Revision : 0;
    Peer->PublishedOffset = Offset;
    Peer->Flags &= ~(BACKEND_CONNECTION_VIEW_CHANGED | BACKEND_CONNECTION_INPUT_PENDING);

    return true;
}

static void
BeginConnectionReply(backend* Backend, uint32_t Index, response* Response, uint32_t Size)
{
    backend_connection* Peer = Backend->Peers + Index;
    shared_memchunk* Shared = nullptr;
    if (Response->SnapshotSlot && !(Peer->MappedSnapshots & (1ull << (Response->SnapshotSlot - 1))))
        Shared = &Backend->Snapshots[Response->SnapshotSlot - 1].Shared;

    TermPushReply(&Peer->Reply, Response, Size, Shared);
    SubmitBackendReply(Backend->Transport.Channels + Index, &Peer->Reply);
}

static void
CompleteConnectionReply(backend* Backend, uint32_t Index)
{
    backend_channel* Channel = Backend->Transport.Channels + Index;
    backend_connection* Peer = Backend->Peers + Index;
    DASSERT(!Channel->ReplyPending);

    response* Response = (response*)Channel->Reply->Region.Begin;
    if (Response->SnapshotSlot)
        Peer->MappedSnapshots |= 1ull << (Response->SnapshotSlot - 1);

    if (Peer->Flags & BACKEND_CONNECTION_STOP)
        Backend->Stop = true;
}

static uint32_t
AcceptConnection(backend* Backend)
{
    uint32_t Slot = AcceptBackendChannel(&Backend->Transport);
    for (uint32_t i = 0; Slot && i < COUNT(Backend->Sessions); ++i) {
        if (Backend->Sessions[i] && Backend->Sessions[i]->Id) {
            Backend->Peers[Slot - 1].SessionId = Backend->Sessions[i]->Id;
            break;
        }
    }

    return Slot;
}

static bool
ReadPty(backend* Backend, backend_session* Session, uint64_t Deadline)
{
    uint8_t* Mark = Backend->Scratch.At;
    uint8_t* Buffer = PUSH_ALLOC_UNINITIALIZED(&Backend->Scratch, uint8_t, 4096);
    bool More = true;

    do {
        if (PTY_QUEUE_CAPACITY - (Session->Pty.End - Session->Pty.Begin) < REPLY_CAPACITY) {
            More = false;
            break;
        }

        uint32_t Size = PtyRead(&Session->Pty, Buffer, 4096);
        if (!Size) {
            More = false;
            break;
        }

        ScreenFeed(&Session->Screen, byteview{Buffer, Size});

        if (Session->Screen.ReplySize) {
            bool Queued = PtyQueue(&Session->Pty, byteview{Session->Screen.Reply, Session->Screen.ReplySize});
            DASSERT(Queued);

            Session->Screen.ReplySize = 0;
        }

        ++Session->Revision;
        ++Backend->Generation;
    } while (GetMonoTimeMicros() < Deadline);

    if (Session->Pty.Eof) {
        ++Session->Revision;
        SessionListChanged(Backend);
    }

    Backend->Scratch.At = Mark;

    return More;
}

static void
SessionNames(backend* Backend)
{
    for (uint32_t i = 0; i < COUNT(Backend->Sessions); ++i) {
        backend_session* Session = Backend->Sessions[i];
        if (!Session || !Session->Id || Session->Pty.Eof)
            continue;

        uint32_t Pid = PtyForegroundPid(&Session->Pty);
        if (!Pid)
            continue;

        if (Pid != Session->Pid) {
            Session->Pid = Pid;
            SessionListChanged(Backend);
        }

        char Name[SESSION_NAME_CAPACITY];
        if (!PtyForegroundName(&Session->Pty, &Backend->Scratch, Pid, Name, sizeof(Name)))
            continue;

        if (strcmp(Name, Session->Name)) {
            snprintf(Session->Name, sizeof(Session->Name), "%s", Name);
            SessionListChanged(Backend);
        }
    }
}
