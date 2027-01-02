static uint32_t
WaylandSlot(uint32_t Id)
{
    if (Id && Id < MAX_OBJECTS)
        return Id;

    if (Id >= SERVER_ID && Id - SERVER_ID < MAX_SERVER_OBJECTS)
        return MAX_OBJECTS + (Id - SERVER_ID);

    return 0;
}

static uint32_t
WaylandKind(connection* Connection, uint32_t Id)
{
    return Connection->Kinds[WaylandSlot(Id)];
}

static uint32_t
WaylandVersion(connection* Connection, uint32_t Id)
{
    return Connection->Versions[WaylandSlot(Id)];
}

static void*
WaylandData(connection* Connection, uint32_t Id)
{
    return Connection->Datas[WaylandSlot(Id)];
}

static void
WaylandSetData(connection* Connection, uint32_t Id, void* Data)
{
    uint32_t Slot = WaylandSlot(Id);
    if (Slot && Connection->Kinds[Slot])
        Connection->Datas[Slot] = Data;
}

static void
WaylandCloseOutFds(connection* Connection, uint32_t Count)
{
    for (uint32_t i = 0; i < Count; ++i)
        IoUringClose(Connection->OutFds[i]);

    Connection->OutFdCount = (uint8_t)(Connection->OutFdCount - Count);
    memmove(Connection->OutFds, Connection->OutFds + Count, Connection->OutFdCount * sizeof(int));
}

static void
WaylandFinishSend(connection* Connection)
{
    if (Connection->Send != IoUringRequest_Done)
        return;

    Connection->Send = IoUringRequest_None;
    int32_t Sent = Connection->Sent;
    if (Sent == -EINTR || Sent == -EAGAIN)
        return;

    if (Sent <= 0) {
        Connection->Failed = true;
        Connection->OutSize = 0;
        WaylandCloseOutFds(Connection, Connection->OutFdCount);
        return;
    }

    WaylandCloseOutFds(Connection, Connection->SendFds);
    Connection->OutSize = (uint16_t)(Connection->OutSize - Sent);
    memmove(Connection->Out, Connection->Out + Sent, Connection->OutSize);
}

static void
WaylandFlush(connection* Connection)
{
    WaylandFinishSend(Connection);
    if (Connection->Send || !Connection->OutSize)
        return;

    Connection->Send = IoUringRequest_Pending;
    Connection->SendFds = Connection->OutFdCount;
    Connection->OutVector = iovec{Connection->Out, Connection->OutSize};

    msghdr* Header = &Connection->OutHeader;
    *Header = msghdr{};
    Header->msg_iov    = &Connection->OutVector;
    Header->msg_iovlen = 1;

    if (Connection->SendFds) {
        uint32_t Size = Connection->SendFds * (uint32_t)sizeof(int);
        Header->msg_control    = Connection->OutControl;
        Header->msg_controllen = CMSG_SPACE(Size);
        cmsghdr* Control = CMSG_FIRSTHDR(Header);
        Control->cmsg_level = SOL_SOCKET;
        Control->cmsg_type  = SCM_RIGHTS;
        Control->cmsg_len   = CMSG_LEN(Size);
        memcpy(CMSG_DATA(Control), Connection->OutFds, Size);
    }

    io_uring_sqe* Entry = IoUringPush(IoUringEvent_Send, (uint32_t)(Connection - App->Connections), 0);
    Entry->opcode    = IORING_OP_SENDMSG;
    Entry->fd        = Connection->Fd;
    Entry->addr      = (uint64_t)Header;
    Entry->len       = 1;
    Entry->msg_flags = MSG_NOSIGNAL;
}

static void
WaylandFlushNow(connection* Connection)
{
    IoUringFlush();
    WaylandFlush(Connection);
    IoUringFlush();
    WaylandFinishSend(Connection);
}

static void
WaylandSubmit(connection* Connection, wayland_buffer* Buffer)
{
    if (Buffer->Overflow && !Connection->Failed) {
        LOG("nyla-wm: command buffer overflow for client %d", (int)Connection->Pid);
        Connection->Failed = true;
    }

    if (!Connection->Failed && (Connection->OutSize + Buffer->Size > CONNECTION_OUT_SIZE ||
                                Connection->OutFdCount + Buffer->FdCount > CONNECTION_MAX_FDS))
        WaylandFlushNow(Connection);

    if (!Connection->Failed && (Connection->OutSize + Buffer->Size > CONNECTION_OUT_SIZE ||
                                Connection->OutFdCount + Buffer->FdCount > CONNECTION_MAX_FDS)) {
        LOG("nyla-wm: client %d is not reading, dropping it", (int)Connection->Pid);
        Connection->Failed = true;
    }

    for (uint32_t i = 0; i < Buffer->FdCount && !Connection->Failed; ++i) {
        int Fd = fcntl(Buffer->Fds[i], F_DUPFD_CLOEXEC, 0);
        if (Fd < 0) {
            Connection->Failed = true;
            break;
        }

        Connection->OutFds[Connection->OutFdCount++] = Fd;
    }

    if (!Connection->Failed && Buffer->Size) {
        memcpy(Connection->Out + Connection->OutSize, Buffer->Region.Begin, Buffer->Size);
        Connection->OutSize = (uint16_t)(Connection->OutSize + Buffer->Size);
    }

    WaylandDiscard(Buffer);
}

static void
WaylandError(connection* Connection, uint32_t Object, uint32_t Code, const char* Format, ...)
{
    if (Connection->Failed)
        return;

    char Text[256];
    va_list Args;
    va_start(Args, Format);
    vsnprintf(Text, sizeof(Text), Format, Args);
    va_end(Args);

    LOG("nyla-wm: client %d error on object %u code %u: %s", (int)Connection->Pid, Object, Code, Text);
    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, 1, DISPLAY_ERROR, WIRE_UINT(Object), WIRE_UINT(Code), WIRE_STRING(Text));
    WaylandSubmit(Connection, Cmd);
    Connection->Failed = true;
}

static void
WaylandNoMemory(connection* Connection)
{
    WaylandError(Connection, 1, DISPLAY_ERROR_NO_MEMORY, "no memory");
}

static bool
WaylandCreate(connection* Connection, uint32_t Id, uint32_t Kind, uint32_t Version, void* Data)
{
    if (Connection->Failed)
        return false;

    if (!Id || Id >= MAX_OBJECTS || Connection->Kinds[Id]) {
        WaylandError(Connection, 1, DISPLAY_ERROR_INVALID_OBJECT, "invalid new id %u", Id);
        return false;
    }

    Connection->Kinds[Id] = (uint8_t)Kind;
    Connection->Versions[Id] = (uint8_t)Version;
    Connection->Datas[Id] = Data;
    Connection->Top = (uint16_t)MAX((uint32_t)Connection->Top, Id + 1);

    return true;
}

static uint32_t
WaylandCreateServer(connection* Connection, uint32_t Kind, uint32_t Version, void* Data)
{
    for (uint32_t i = 0; i < MAX_SERVER_OBJECTS && !Connection->Failed; ++i) {
        uint32_t Slot = MAX_OBJECTS + i;
        if (Connection->Kinds[Slot])
            continue;

        Connection->Kinds[Slot] = (uint8_t)Kind;
        Connection->Versions[Slot] = (uint8_t)Version;
        Connection->Datas[Slot] = Data;
        Connection->ServerTop = (uint16_t)MAX((uint32_t)Connection->ServerTop, i + 1);

        return SERVER_ID + i;
    }

    WaylandNoMemory(Connection);

    return 0;
}

static void
WaylandRemove(connection* Connection, uint32_t Id)
{
    uint32_t Slot = WaylandSlot(Id);
    if (!Slot || !Connection->Kinds[Slot])
        return;

    Connection->Kinds[Slot] = Object_None;
    Connection->Versions[Slot] = 0;
    Connection->Datas[Slot] = nullptr;

    if (Id >= SERVER_ID)
        return;

    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, 1, DISPLAY_DELETE_ID, WIRE_UINT(Id));
    WaylandSubmit(Connection, Cmd);
}

static uint32_t
WaylandNextOf(connection* Connection, uint32_t Kind, uint32_t After)
{
    uint32_t Slot = After ? WaylandSlot(After) + 1 : 1;

    for (; Slot < Connection->Top; ++Slot) {
        if (Connection->Kinds[Slot] == Kind)
            return Slot;
    }

    for (Slot = MAX(Slot, (uint32_t)MAX_OBJECTS); Slot < MAX_OBJECTS + Connection->ServerTop; ++Slot) {
        if (Connection->Kinds[Slot] == Kind)
            return SERVER_ID + (Slot - MAX_OBJECTS);
    }

    return 0;
}

static void
WaylandBadMessage(connection* Connection, wayland_message* M)
{
    WaylandError(Connection, M->Object, DISPLAY_ERROR_INVALID_METHOD, "bad arguments for opcode %u", (uint32_t)M->Opcode);
    M->At = M->End;
}

static uint32_t
WaylandUint(connection* Connection, wayland_message* M)
{
    if (M->End - M->At < 4) {
        WaylandBadMessage(Connection, M);
        return 0;
    }

    uint32_t Value = *(uint32_t*)M->At;
    M->At += 4;

    return Value;
}

static int32_t
WaylandInt(connection* Connection, wayland_message* M)
{
    return (int32_t)WaylandUint(Connection, M);
}

static double
WaylandFixed(connection* Connection, wayland_message* M)
{
    return WaylandInt(Connection, M) / 256.0;
}

static void*
WaylandArray(connection* Connection, wayland_message* M, uint32_t* Size)
{
    *Size = WaylandUint(Connection, M);
    if (*Size > (uint32_t)(M->End - M->At)) {
        WaylandBadMessage(Connection, M);
        *Size = 0;
        return nullptr;
    }

    void* Bytes = M->At;
    M->At += MIN(WaylandAlign(*Size), (uint32_t)(M->End - M->At));

    return Bytes;
}

static char*
WaylandStringOrNull(connection* Connection, wayland_message* M)
{
    uint32_t Size = 0;
    char* Text = (char*)WaylandArray(Connection, M, &Size);
    if (!Size)
        return nullptr;

    if (strnlen(Text, Size) != Size - 1) {
        WaylandBadMessage(Connection, M);
        return nullptr;
    }

    return Text;
}

static char*
WaylandString(connection* Connection, wayland_message* M)
{
    char* Text = WaylandStringOrNull(Connection, M);
    if (!Text)
        WaylandBadMessage(Connection, M);

    return Text;
}

static bool
WaylandEndRequest(connection* Connection, wayland_message* M)
{
    if (M->At != M->End)
        WaylandBadMessage(Connection, M);

    return !Connection->Failed;
}

static bool
WaylandRequireVersion(connection* Connection, wayland_message* M, uint32_t Version)
{
    if (WaylandVersion(Connection, M->Object) >= Version)
        return true;

    WaylandBadMessage(Connection, M);
    return false;
}

static uint32_t
WaylandObjectOrNull(connection* Connection, wayland_message* M, uint32_t Kind)
{
    uint32_t Id = WaylandUint(Connection, M);
    if (Id && WaylandKind(Connection, Id) != Kind) {
        WaylandError(Connection, M->Object, DISPLAY_ERROR_INVALID_OBJECT, "invalid object %u", Id);
        return 0;
    }

    return Id;
}

static uint32_t
WaylandObject(connection* Connection, wayland_message* M, uint32_t Kind)
{
    uint32_t Id = WaylandObjectOrNull(Connection, M, Kind);
    if (!Id)
        WaylandBadMessage(Connection, M);

    return Id;
}

static int
WaylandFd(connection* Connection, wayland_message* M)
{
    if (!Connection->InFdCount) {
        WaylandBadMessage(Connection, M);
        return -1;
    }

    int Fd = Connection->InFds[0];
    --Connection->InFdCount;
    memmove(Connection->InFds, Connection->InFds + 1, Connection->InFdCount * sizeof(int));

    return Fd;
}

static void
WaylandReceive(connection* Connection)
{
    if (Connection->InStart) {
        memmove(Connection->In, Connection->In + Connection->InStart, Connection->InSize - Connection->InStart);
        Connection->InSize = (uint16_t)(Connection->InSize - Connection->InStart);
        Connection->InStart = 0;
    }

    Connection->Receive = IoUringRequest_Pending;
    Connection->InVector = iovec{Connection->In + Connection->InSize, (size_t)(CONNECTION_IN_SIZE - Connection->InSize)};

    msghdr* Header = &Connection->InHeader;
    *Header = msghdr{};
    Header->msg_iov        = &Connection->InVector;
    Header->msg_iovlen     = 1;
    Header->msg_control    = Connection->InControl;
    Header->msg_controllen = sizeof(Connection->InControl);

    io_uring_sqe* Entry = IoUringPush(IoUringEvent_Receive, (uint32_t)(Connection - App->Connections), 0);
    Entry->opcode    = IORING_OP_RECVMSG;
    Entry->fd        = Connection->Fd;
    Entry->addr      = (uint64_t)Header;
    Entry->len       = 1;
    Entry->ioprio    = IORING_RECVSEND_POLL_FIRST;
    Entry->msg_flags = MSG_CMSG_CLOEXEC;
}

static void
WaylandFinishReceive(connection* Connection)
{
    Connection->Receive = IoUringRequest_None;
    int32_t Received = Connection->Received;
    if (Received == -EINTR || Received == -EAGAIN)
        return;

    if (Received <= 0) {
        Connection->Failed = true;
        return;
    }

    msghdr* Message = &Connection->InHeader;
    Connection->InSize = (uint16_t)(Connection->InSize + Received);

    for (cmsghdr* Header = CMSG_FIRSTHDR(Message); Header; Header = CMSG_NXTHDR(Message, Header)) {
        if (Header->cmsg_level != SOL_SOCKET || Header->cmsg_type != SCM_RIGHTS)
            continue;

        int* Fds = (int*)CMSG_DATA(Header);
        uint32_t Count = (uint32_t)((Header->cmsg_len - CMSG_LEN(0)) / sizeof(int));

        for (uint32_t i = 0; i < Count; ++i) {
            if (!Connection->Used || Connection->InFdCount == COUNT(Connection->InFds)) {
                IoUringClose(Fds[i]);
                Connection->Failed = true;
                continue;
            }

            Connection->InFds[Connection->InFdCount++] = Fds[i];
        }
    }

    if (Message->msg_flags & MSG_CTRUNC)
        Connection->Failed = true;
}

static bool
WaylandNext(connection* Connection, wayland_message* M)
{
    if (Connection->Failed || Connection->InSize - Connection->InStart < 8)
        return false;

    uint8_t* Start = Connection->In + Connection->InStart;
    uint32_t* Header = (uint32_t*)Start;
    uint32_t Size = Header[1] >> 16;
    if (Size < 8 || (Size & 3) || Size > MAX_MESSAGE_SIZE) {
        WaylandError(Connection, 1, DISPLAY_ERROR_INVALID_METHOD, "bad message size %u", Size);
        return false;
    }

    if (Connection->InSize - Connection->InStart < Size)
        return false;

    Connection->InStart = (uint16_t)(Connection->InStart + Size);

    *M = wayland_message{};
    M->Object = Header[0];
    M->Opcode = (uint16_t)Header[1];
    M->At = Start + 8;
    M->End = Start + Size;

    return true;
}

static uint32_t
NextSerial()
{
    if (!++App->Serial)
        ++App->Serial;

    return App->Serial;
}

static uint32_t
WaylandGlobalIndex(uint32_t Kind)
{
    uint32_t Index = 0;
    while (Index < COUNT(Globals) && Globals[Index].Kind != Kind)
        ++Index;

    DASSERT(Index < COUNT(Globals));
    return Index;
}

static bool
WaylandGlobalEnabled(uint32_t Kind)
{
    return (App->GlobalsEnabled & (1u << WaylandGlobalIndex(Kind))) != 0;
}

static void
WaylandPushGlobal(wayland_buffer* Cmd, uint32_t Registry, uint32_t Index)
{
    global* Global = &Globals[Index];
    WAYLAND_PUSH(Cmd, Registry, REGISTRY_GLOBAL, WIRE_UINT(Index + 1), WIRE_STRING(Global->Interface),
                 WIRE_UINT(Global->Version));
}

static void
WaylandEnableGlobal(uint32_t Kind)
{
    uint32_t Index = WaylandGlobalIndex(Kind);
    App->GlobalsEnabled |= 1u << Index;
    wayland_buffer* Cmd = &App->WaylandCmd;
    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i) {
        connection* Connection = &App->Connections[i];
        if (!Connection->Used || Connection->Failed)
            continue;

        for (uint32_t Id = 0; (Id = WaylandNextOf(Connection, Object_Registry, Id));) {
            WaylandPushGlobal(Cmd, Id, Index);
            WaylandSubmit(Connection, Cmd);
        }
    }
}

static uint32_t
MakeHandle(uint16_t Generation, uint32_t Slot)
{
    return ((uint32_t)Generation << 16) | (Slot + 1);
}

static uint32_t
HandleSlot(uint32_t Handle)
{
    return (Handle & 0xFFFF) - 1;
}

static uint16_t
NextGeneration()
{
    return ++App->Generation;
}

static surface_window*
WindowFromObject(connection* Connection, uint32_t Id)
{
    return (surface_window*)WaylandData(Connection, Id);
}

static client*
ClientFromId(uint16_t Id)
{
    DASSERT(Id && Id <= MAX_CLIENTS);

    return &App->Clients[Id - 1];
}

static uint16_t
ClientId(client* Client)
{
    return (uint16_t)(Client - App->Clients + 1);
}

static void
WindowLogicalSize(surface_window* Window, uint32_t* Width, uint32_t* Height)
{
    if (Window->DestWidth > 0 && Window->DestHeight > 0) {
        *Width = (uint32_t)Window->DestWidth;
        *Height = (uint32_t)Window->DestHeight;
    } else if (Window->SourceSet) {
        *Width = (uint32_t)Window->Source[2];
        *Height = (uint32_t)Window->Source[3];
    } else {
        uint32_t Scale = (uint32_t)MAX(Window->Scale, 1);
        *Width = Window->Width / Scale;
        *Height = Window->Height / Scale;
    }
}

static surface_window*
WindowParent(surface_window* Window)
{
    return Window->Popup ? App->Popups[Window->Popup - 1].Parent : Window->Parent;
}

static surface_window*
WindowFromHandle(uint32_t Handle)
{
    uint32_t Slot = HandleSlot(Handle);
    if (!Handle || Slot >= MAX_WINDOWS)
        return nullptr;

    surface_window* Window = &App->Windows[Slot];
    return Window->Handle == Handle ? Window : nullptr;
}

static client*
ClientFromHandle(uint32_t Handle)
{
    uint32_t Slot = HandleSlot(Handle);
    if (!Handle || Slot >= MAX_CLIENTS)
        return nullptr;

    client* Client = &App->Clients[Slot];
    return Client->Handle == Handle ? Client : nullptr;
}
