#define WAYLAND_BUFFER_SIZE 4096
#define WAYLAND_BUFFER_FDS 4

struct wayland_buffer
{
    alloc    Region;
    bool     Overflow;
    uint8_t  FdCount;
    uint16_t Size;
    int      Fds[WAYLAND_BUFFER_FDS];
};

#define WAYLAND_PUSH(Buffer, Object, Opcode, ...)                                                                      \
    do {                                                                                                               \
        wayland_buffer* WB = (Buffer);                                                                                 \
        uint16_t WS = WaylandBegin(WB, (Object), (Opcode));                                                            \
        __VA_ARGS__;                                                                                                   \
        WaylandEnd(WB, WS);                                                                                            \
    } while (0)

#define WIRE_UINT(V) WaylandPutUint(WB, (V))
#define WIRE_INT(V) WaylandPutInt(WB, (V))
#define WIRE_FIXED(V) WaylandPutFixed(WB, (V))
#define WIRE_STRING(V) WaylandPutString(WB, (V))
#define WIRE_ARRAY(P, N) WaylandPutArray(WB, (P), (N))
#define WIRE_FD(V) WaylandPutFd(WB, (V))

static uint32_t
WaylandAlign(uint32_t Size)
{
    return (Size + 3) & ~3u;
}

static void
WaylandPutUint(wayland_buffer* Buffer, uint32_t Value)
{
    if (Buffer->Overflow || Buffer->Size + 4 > WAYLAND_BUFFER_SIZE) {
        Buffer->Overflow = true;
        return;
    }

    *PUSH_ALLOC_UNINITIALIZED(&Buffer->Region, uint32_t, 1) = Value;
    Buffer->Size = (uint16_t)(Buffer->Size + 4);
}

static void
WaylandPutInt(wayland_buffer* Buffer, int32_t Value)
{
    WaylandPutUint(Buffer, (uint32_t)Value);
}

static void
WaylandPutFixed(wayland_buffer* Buffer, double Value)
{
    WaylandPutUint(Buffer, (uint32_t)(int32_t)(Value * 256.0));
}

static void
WaylandPutArray(wayland_buffer* Buffer, void* Bytes, uint32_t Size)
{
    WaylandPutUint(Buffer, Size);
    if (Buffer->Overflow || Size > WAYLAND_BUFFER_SIZE || Buffer->Size + WaylandAlign(Size) > WAYLAND_BUFFER_SIZE) {
        Buffer->Overflow = true;
        return;
    }

    if (!Size)
        return;

    uint32_t Aligned = WaylandAlign(Size);
    uint8_t* Data = PUSH_ALLOC_UNINITIALIZED(&Buffer->Region, uint8_t, Aligned);
    memcpy(Data, Bytes, Size);
    memset(Data + Size, 0, Aligned - Size);
    Buffer->Size = (uint16_t)(Buffer->Size + Aligned);
}

static void
WaylandPutString(wayland_buffer* Buffer, const char* Text)
{
    if (!Text) {
        WaylandPutUint(Buffer, 0);
        return;
    }

    WaylandPutArray(Buffer, (void*)Text, (uint32_t)strlen(Text) + 1);
}

static void
WaylandPutFd(wayland_buffer* Buffer, int Fd)
{
    if (Buffer->FdCount == WAYLAND_BUFFER_FDS) {
        Buffer->Overflow = true;
        return;
    }

    Buffer->Fds[Buffer->FdCount++] = Fd;
}

static uint16_t
WaylandBegin(wayland_buffer* Buffer, uint32_t Object, uint32_t Opcode)
{
    if (!Buffer->Region.Begin)
        Buffer->Region = AllocAlloc(MEMCHUNK_SIZE);

    uint16_t Start = Buffer->Size;
    WaylandPutUint(Buffer, Object);
    WaylandPutUint(Buffer, Opcode);

    return Start;
}

static void
WaylandEnd(wayland_buffer* Buffer, uint16_t Start)
{
    if (Buffer->Overflow)
        return;

    uint32_t* Header = (uint32_t*)(Buffer->Region.Begin + Start);
    Header[1] |= (uint32_t)(Buffer->Size - Start) << 16;
}

static void
WaylandDiscard(wayland_buffer* Buffer)
{
    RewindAlloc(&Buffer->Region);
    Buffer->Size = 0;
    Buffer->FdCount = 0;
    Buffer->Overflow = false;
}

static ssize_t
WaylandSendBytes(int Fd, uint8_t* Bytes, uint32_t Size, int* Fds, uint32_t FdCount, int Flags)
{
    iovec Vector{Bytes, Size};
    msghdr Message{};
    Message.msg_iov = &Vector;
    Message.msg_iovlen = 1;

    alignas(cmsghdr) uint8_t Control[CMSG_SPACE(sizeof(int) * 32)];
    if (FdCount) {
        DASSERT(FdCount <= 32);
        memset(Control, 0, sizeof(Control));
        Message.msg_control = Control;
        Message.msg_controllen = CMSG_SPACE(sizeof(int) * FdCount);
        cmsghdr* Header = CMSG_FIRSTHDR(&Message);
        Header->cmsg_level = SOL_SOCKET;
        Header->cmsg_type = SCM_RIGHTS;
        Header->cmsg_len = CMSG_LEN(sizeof(int) * FdCount);
        memcpy(CMSG_DATA(Header), Fds, sizeof(int) * FdCount);
    }

    return sendmsg(Fd, &Message, MSG_NOSIGNAL | Flags);
}
