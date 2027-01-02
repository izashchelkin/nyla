static void
InitBackendListenerTransport(backend_listener_transport* Listener)
{
    *Listener = backend_listener_transport{};
    Listener->Fd = -1;
}

static bool
BackendListen(backend_listener_transport* Listener, const char* Path)
{
    sockaddr_un Address{};

    if (!SocketAddress(&Address, Path))
        return false;

    Listener->Fd = CreateSocket();
    if (Listener->Fd < 0)
        return false;

    if (!SetNonblocking(Listener->Fd))
        return false;

    mode_t Mask = umask(0077);
    int Bound = bind(Listener->Fd, (sockaddr*)&Address, sizeof(Address));
    umask(Mask);

    if (Bound < 0)
        return false;

    Listener->Bound = true;

    return listen(Listener->Fd, MAX_CONNECTIONS) == 0;
}

static void
BackendRemoveEndpoint(backend_listener_transport* Listener, const char* Path)
{
    if (Listener->Bound)
        unlink(Path);
}

static int
BackendAccept(backend_listener_transport* Listener)
{
    int Fd = accept(Listener->Fd, nullptr, nullptr);
    if (Fd < 0)
        return -1;

    if (fcntl(Fd, F_SETFD, FD_CLOEXEC) < 0) {
        close(Fd);

        return -1;
    }

    if (!SetNonblocking(Fd)) {
        close(Fd);

        return -1;
    }

    return Fd;
}

static void
BackendDisconnect(backend_channel* Connection)
{
    if (Connection->Fd >= 0)
        close(Connection->Fd);

    Connection->Fd = -1;
}

static void
BackendCloseFd(int Fd)
{
    if (Fd >= 0)
        close(Fd);
}

static int
BackendListenerFd(backend_listener_transport* Listener)
{
    return Listener->Fd;
}

static int
BackendConnectionFd(backend_channel* Connection)
{
    return Connection->Fd;
}

static int32_t
BackendRead(backend_channel* Connection, uint8_t* Bytes, uint32_t Size)
{
    ssize_t Received = recv(Connection->Fd, Bytes, Size, 0);
    if (Received < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
        return 0;

    return Received > 0 ? (int32_t)Received : -1;
}

static int32_t
BackendWrite(backend_channel* Connection, uint8_t* Data, uint32_t Size, shared_memchunk* Shared)
{
    iovec Bytes{Data, Size};
    alignas(cmsghdr) uint8_t Control[CMSG_SPACE(sizeof(int))]{};

    msghdr Message{};
    Message.msg_iov = &Bytes;
    Message.msg_iovlen = 1;

    if (Shared) {
        Message.msg_control = Control;
        Message.msg_controllen = sizeof(Control);

        cmsghdr* Header = CMSG_FIRSTHDR(&Message);
        Header->cmsg_level = SOL_SOCKET;
        Header->cmsg_type = SCM_RIGHTS;
        Header->cmsg_len = CMSG_LEN(sizeof(int));
        *(int*)CMSG_DATA(Header) = Shared->ReadHandle;
    }

    ssize_t Written = sendmsg(Connection->Fd, &Message, 0);
    if (Written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
        return 0;

    if (SHARED_SEND_RETRY_EMSGSIZE && Written < 0 && Shared && errno == EMSGSIZE)
        return 0;

    return Written > 0 ? (int32_t)Written : -1;
}

static void
InitBackendChannel(backend_channel* Channel)
{
    request* Request = Channel->Request;
    memset(Channel, 0, sizeof(*Channel));
    Channel->Request = Request;
    Channel->Fd      = -1;
}

static void
InitBackendTransport(backend_transport* Transport)
{
    memset(Transport, 0, sizeof(*Transport));
    InitBackendListenerTransport(&Transport->Listener);

    for (uint32_t i = 0; i < COUNT(Transport->Channels); ++i)
        InitBackendChannel(Transport->Channels + i);
}

static void
SubmitBackendReply(backend_channel* Channel, term_command_buffer* Cmd)
{
    DASSERT(!Channel->ReplyPending && !Channel->Received);

    Channel->Reply        = Cmd;
    Channel->Sent         = 0;
    Channel->ReplyPending = true;
}
