static void
DisconnectBackendChannel(backend_channel* Channel)
{
    BackendDisconnect(Channel);
    InitBackendChannel(Channel);
}

static uint32_t
AcceptBackendChannel(backend_transport* Transport)
{
    intptr_t Fd = BackendAccept(&Transport->Listener);
    if (Fd < 0)
        return 0;

    for (uint32_t i = 0; i < COUNT(Transport->Channels); ++i) {
        backend_channel* Channel = Transport->Channels + i;
        if (BackendConnectionFd(Channel) < 0) {
            Channel->Fd = Fd;

            return i + 1;
        }
    }

    BackendCloseFd(Fd);

    return 0;
}

static backend_io_result
ReadBackendRequest(backend_channel* Channel)
{
    DASSERT(!Channel->ReplyPending);

    if (!Channel->Request)
        Channel->Request = PushRequest(&PermanentAlloc);

    while (Channel->Received < REQUEST_HEADER_SIZE) {
        int32_t Received = BackendRead(Channel, (uint8_t*)Channel->Request + Channel->Received,
                                       REQUEST_HEADER_SIZE - Channel->Received);
        if (Received < 0)
            return BackendIoDisconnected;

        if (!Received)
            return BackendIoPending;

        Channel->Received += (uint16_t)Received;
    }

    if (Channel->Request->Size > INPUT_CAPACITY)
        return BackendIoDisconnected;

    while (Channel->Received - REQUEST_HEADER_SIZE < Channel->Request->Size) {
        uint32_t At = Channel->Received - REQUEST_HEADER_SIZE;
        int32_t Received = BackendRead(Channel, Channel->Request->Data + At, Channel->Request->Size - At);
        if (Received < 0)
            return BackendIoDisconnected;

        if (!Received)
            return BackendIoPending;

        Channel->Received += (uint16_t)Received;
    }

    Channel->Received = 0;

    return BackendIoComplete;
}

static backend_io_result
WriteBackendReply(backend_channel* Channel)
{
    DASSERT(Channel->ReplyPending);

    term_command_buffer* Cmd = Channel->Reply;
    byteview Bytes = TermCommandBytes(Cmd, Channel->Sent);
    int32_t Written = BackendWrite(Channel, Bytes.Data, (uint32_t)Bytes.Size, Cmd->Shared);
    if (Written < 0)
        return BackendIoDisconnected;

    if (!Written)
        return BackendIoPending;

    Cmd->Shared = nullptr;
    Channel->Sent += (uint32_t)Written;
    if (Channel->Sent < TermCommandSize(Cmd))
        return BackendIoPending;

    Channel->ReplyPending = false;

    return BackendIoComplete;
}
