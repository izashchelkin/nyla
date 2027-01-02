static void
InitConnection(connection* Connection, alloc* Scratch)
{
    alloc Region = Connection->Outgoing.Region;
    uint8_t* Payload = Connection->Payload;
    uint32_t PayloadCapacity = Connection->PayloadCapacity;
    memset(Connection, 0, sizeof(*Connection));
    Connection->Outgoing.Region = Region;
    Connection->Payload = Payload;
    Connection->PayloadCapacity = PayloadCapacity;
    Connection->Scratch = Scratch;
    Connection->Flags = CONNECTION_PALETTE_WANTED;
    InitTransport(&Connection->Transport);
}

static void
Disconnect(connection* Connection)
{
    for (uint32_t i = 0; i < COUNT(Connection->Shared); ++i)
        CloseSharedMemChunk(Connection->Shared + i);

    TransportDisconnect(&Connection->Transport);
    InitConnection(Connection, Connection->Scratch);
}

static bool
Connect(connection* Connection, const char* Path)
{
    DASSERT(!(Connection->Flags & CONNECTION_PENDING));

    return TransportConnect(&Connection->Transport, Path);
}

static bool
ConnectionConnected(connection* Connection)
{
    return TransportConnected(&Connection->Transport);
}

static intptr_t
ConnectionFd(connection* Connection)
{
    return TransportFd(&Connection->Transport);
}

static bool
SubmitRequest(connection* Connection, term_command_buffer* Cmd)
{
    if (Connection->Flags & CONNECTION_PENDING)
        return false;

    if (!ConnectionConnected(Connection))
        return false;

    DASSERT(Cmd == &Connection->Outgoing);
    request* Request = (request*)Cmd->Region.Begin;
    DASSERT(Request->Size <= INPUT_CAPACITY);
    Cmd->Body = byteview{Request->Data, Request->Size};
    Connection->Request = Request;
    Connection->Response = response{};
    Connection->Sent = 0;
    Connection->PayloadReceived = 0;
    Connection->Flags |= CONNECTION_PENDING;

    return true;
}

static bool
ReceiveSnapshot(connection* Connection, response* Response)
{
    if (TransportHasSharedHandle(&Connection->Transport)) {
        shared_memchunk* Shared = Connection->Shared + Response->SnapshotSlot - 1;
        CloseSharedMemChunk(Shared);

        if (!TransportImportShared(&Connection->Transport, Shared, SNAPSHOT_CAPACITY))
            return false;
    }

    snapshot_header* Snapshot = (snapshot_header*)Connection->Shared[Response->SnapshotSlot - 1].Data;
    if (!Snapshot)
        return false;

    if (AtomicLoad64(&Snapshot->Generation) != Response->Generation)
        return false;

    if (!SnapshotValid(Snapshot, Response->PayloadSize))
        return false;

    Connection->Snapshot = Snapshot;

    return true;
}

static bool
RequestWriting(connection* Connection)
{
    return (Connection->Flags & CONNECTION_PENDING) && Connection->Sent < TermCommandSize(&Connection->Outgoing);
}

static bool
ProgressRequest(connection* Connection)
{
    while (RequestWriting(Connection)) {
        byteview Bytes = TermCommandBytes(&Connection->Outgoing, Connection->Sent);
        int32_t Written = TransportWrite(&Connection->Transport, Bytes.Data, (uint32_t)Bytes.Size);
        if (Written < 0)
            return false;

        if (!Written)
            return true;

        Connection->Sent += (uint16_t)Written;
    }

    while (Connection->Received < sizeof(Connection->Incoming)) {
        int32_t Size = TransportReadResponse(&Connection->Transport, Connection->Scratch, (uint8_t*)&Connection->Incoming + Connection->Received,
                                     sizeof(Connection->Incoming) - Connection->Received);
        if (Size < 0)
            return false;

        if (!Size)
            return true;

        Connection->Received += (uint32_t)Size;
    }

    response* Response = &Connection->Incoming;
    if (Response->Status == StatusSnapshotReady) {
        if (!(Connection->Flags & CONNECTION_SUBSCRIBED) || ((Connection->Flags & CONNECTION_SNAPSHOT_READY) != 0))
            return false;

        if (!SnapshotResponseValid(Response) || !ReceiveSnapshot(Connection, Response))
            return false;

        Connection->Flags |= CONNECTION_SNAPSHOT_READY;
        Connection->Received = 0;
        TransportFinishResponse(&Connection->Transport);

        return true;
    }

    if (!(Connection->Flags & CONNECTION_PENDING) || !ResponseValid(Connection->Request, Response))
        return false;

    if (Connection->Request->Operation == RequestSnapshot && Response->Status == StatusOk) {
        if (!ReceiveSnapshot(Connection, Response))
            return false;
    } else if (TransportHasSharedHandle(&Connection->Transport)) {
        return false;
    }

    if ((Connection->Request->Operation == RequestCopySelection || Connection->Request->Operation == RequestSearch ||
         Connection->Request->Operation == RequestSearchOverview || Connection->Request->Operation == RequestForegroundPid ||
         Connection->Request->Operation == RequestPalette) &&
        Response->Status == StatusOk) {
        if (!Connection->Payload) {
            Connection->Payload = PushAllocUninitialized(&PermanentAlloc, 1, MAX_COPY_SIZE, alignof(uint64_t));
            Connection->PayloadCapacity = MAX_COPY_SIZE;
        }

        if (Response->PayloadSize > Connection->PayloadCapacity)
            return false;

        while (Connection->PayloadReceived < Response->PayloadSize) {
            int32_t Size = TransportRead(&Connection->Transport, Connection->Scratch, Connection->Payload + Connection->PayloadReceived,
                                         Response->PayloadSize - Connection->PayloadReceived);
            if (Size < 0)
                return false;

            if (TransportHasSharedHandle(&Connection->Transport))
                return false;

            if (!Size)
                return true;

            Connection->PayloadReceived += (uint32_t)Size;
        }
    }

    if (Connection->Request->Operation == RequestSubscribe && Response->Status == StatusOk)
        Connection->Flags |= CONNECTION_SUBSCRIBED;

    Connection->Response = *Response;
    Connection->Received = 0;
    TransportFinishResponse(&Connection->Transport);
    Connection->Flags &= ~(CONNECTION_PENDING);

    return true;
}

static bool
SubmitRequestAndWait(connection* Connection, term_command_buffer* Cmd, response* Response)
{
    if (!SubmitRequest(Connection, Cmd))
        return false;

    while (Connection->Flags & CONNECTION_PENDING) {
        if (!ProgressRequest(Connection))
            return false;

        if (((Connection->Flags & CONNECTION_PENDING) != 0) &&
            !TransportWait(&Connection->Transport, RequestWriting(Connection), 15000))
            return false;
    }

    *Response = Connection->Response;

    return Response->Status == StatusOk;
}
