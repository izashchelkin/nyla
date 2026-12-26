#define MAX_RECEIVED_HANDLES 512

static void
InitTransport(connection_transport* Transport)
{
    *Transport = connection_transport{};
    Transport->Fd = Transport->SharedFd = -1;
}

static bool
TransportConnected(connection_transport* Transport)
{
    return Transport->Fd >= 0;
}

static void
TransportDisconnect(connection_transport* Transport)
{
    if (Transport->SharedFd >= 0)
        close(Transport->SharedFd);

    if (Transport->Fd >= 0)
        close(Transport->Fd);

    InitTransport(Transport);
}

static bool
TransportConnect(connection_transport* Transport, const char* Path)
{
    bool Connected = TransportConnected(Transport);
    DASSERT(!Connected);

    sockaddr_un Address{};

    if (!SocketAddress(&Address, Path))
        return false;

    int Fd = CreateSocket();
    if (Fd < 0)
        return false;

    if (!SetNonblocking(Fd)) {
        int Error = errno;
        close(Fd);
        errno = Error;

        return false;
    }

    if (connect(Fd, (sockaddr*)&Address, sizeof(Address)) < 0) {
        int Error = errno;
        close(Fd);
        errno = Error;

        return false;
    }

    Transport->Fd = Fd;

    return true;
}

static int32_t
TransportWrite(connection_transport* Transport, uint8_t* Bytes, uint32_t Size)
{
    ssize_t Written;

    do {
        Written = send(Transport->Fd, Bytes, Size, 0);
    } while (Written < 0 && errno == EINTR);

    if (Written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
        return 0;

    return Written > 0 ? (int32_t)Written : -1;
}

static bool
TransportReceiveHandles(connection_transport* Transport, msghdr* Message, uint32_t Capacity)
{
    uint8_t* Control = (uint8_t*)Message->msg_control;
    bool Ok = !(Message->msg_flags & MSG_CTRUNC) && Message->msg_controllen <= Capacity;
    Message->msg_controllen = MinU64((uint64_t)Message->msg_controllen, (uint64_t)Capacity);
    int SharedFd = -1;

    for (cmsghdr* Header = CMSG_FIRSTHDR(Message); Header; Header = CMSG_NXTHDR(Message, Header)) {
        size_t Available = Control + Message->msg_controllen - (uint8_t*)Header;
        if (Available < CMSG_LEN(0) || Header->cmsg_len < CMSG_LEN(0)) {
            Ok = false;
            break;
        }

        size_t Length = MinU64((uint64_t)Header->cmsg_len, (uint64_t)Available);
        if (Header->cmsg_len > Available)
            Ok = false;

        if (Header->cmsg_level == SOL_SOCKET && Header->cmsg_type == SCM_RIGHTS) {
            size_t Size = Length - CMSG_LEN(0);
            if (Size % sizeof(int))
                Ok = false;

            for (size_t i = 0; i < Size / sizeof(int); ++i) {
                int Fd = ((int*)CMSG_DATA(Header))[i];

                if (Ok && Transport->SharedFd < 0 && SharedFd < 0 && fcntl(Fd, F_SETFD, FD_CLOEXEC) == 0) {
                    SharedFd = Fd;
                } else {
                    close(Fd);
                    Ok = false;
                }
            }
        }

        if (Header->cmsg_len > Available)
            break;
    }

    if (!Ok && SharedFd >= 0)
        close(SharedFd);

    if (Ok && SharedFd >= 0)
        Transport->SharedFd = SharedFd;

    return Ok;
}

static int32_t
TransportReadMessage(connection_transport* Transport, uint8_t* Bytes, uint32_t Size, uint8_t* Control, uint32_t Capacity)
{
    iovec Buffer{Bytes, Size};

    msghdr Message{};
    Message.msg_iov = &Buffer;
    Message.msg_iovlen = 1;
    Message.msg_control = Control;

    ssize_t Received;

    do {
        Message.msg_controllen = Capacity;
        Message.msg_flags = 0;
        Received = recvmsg(Transport->Fd, &Message, 0);
    } while (Received < 0 && errno == EINTR);

    if (Received < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
        return 0;

    if (Received <= 0)
        return -1;

    return TransportReceiveHandles(Transport, &Message, Capacity) ? (int32_t)Received : -1;
}

static int32_t
TransportRead(connection_transport* Transport, alloc* Scratch, uint8_t* Bytes, uint32_t Size)
{
    uint8_t* Mark = Scratch->At;
    uint32_t Capacity = CMSG_SPACE(MAX_RECEIVED_HANDLES * sizeof(int));
    uint8_t* Control = (uint8_t*)PUSH_ALLOC_UNINITIALIZED(Scratch, uint64_t, (Capacity + 7) / 8);
    int32_t Received = TransportReadMessage(Transport, Bytes, Size, Control, Capacity);
    Scratch->At = Mark;

    return Received;
}

static bool
TransportHasSharedHandle(connection_transport* Transport)
{
    return Transport->SharedFd >= 0;
}

static int32_t
TransportReadResponse(connection_transport* Transport, alloc* Scratch, uint8_t* Bytes, uint32_t Size)
{
    return TransportRead(Transport, Scratch, Bytes, Size);
}

static void
TransportFinishResponse(connection_transport* Transport)
{
}

static bool
TransportImportShared(connection_transport* Transport, shared_memchunk* Shared, uint64_t Size)
{
    bool HasShared = TransportHasSharedHandle(Transport);
    DASSERT(HasShared);

    int Fd = Transport->SharedFd;
    Transport->SharedFd = -1;

    bool Ok = ImportSharedMemChunk(Shared, Fd, Size);
    close(Fd);

    return Ok;
}

static bool
TransportWait(connection_transport* Transport, bool Writing, uint32_t TimeoutMs)
{
    pollfd Fd{Transport->Fd, (short)(Writing ? POLLOUT : POLLIN), 0};
    int Result = poll(&Fd, 1, TimeoutMs);

    return Result > 0 || (Result < 0 && errno == EINTR);
}

static int
TransportFd(connection_transport* Transport)
{
    return Transport->Fd;
}

static bool
TransportWriteReady(connection_transport* Transport)
{
    return false;
}
