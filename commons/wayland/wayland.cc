#define WAYLAND_MAX_OBJECTS 1024
#define WAYLAND_MAX_SERVER_OBJECTS 256
#define WAYLAND_SERVER_ID 0xff000000u
#define WAYLAND_OUT_SIZE 8192
#define WAYLAND_IN_SIZE 8192
#define WAYLAND_MAX_FDS 28
#define WAYLAND_DEAD 0x8000

#define DISPLAY_SYNC 0
#define DISPLAY_GET_REGISTRY 1
#define DISPLAY_ERROR 0
#define DISPLAY_DELETE_ID 1

#define REGISTRY_BIND 0
#define REGISTRY_GLOBAL 0
#define REGISTRY_GLOBAL_REMOVE 1

#define CALLBACK_DONE 0

#define COMPOSITOR_CREATE_SURFACE 0
#define COMPOSITOR_CREATE_REGION 1

#define SURFACE_DESTROY 0
#define SURFACE_ATTACH 1
#define SURFACE_DAMAGE 2
#define SURFACE_FRAME 3
#define SURFACE_SET_OPAQUE_REGION 4
#define SURFACE_SET_INPUT_REGION 5
#define SURFACE_COMMIT 6
#define SURFACE_SET_BUFFER_TRANSFORM 7
#define SURFACE_SET_BUFFER_SCALE 8
#define SURFACE_DAMAGE_BUFFER 9
#define SURFACE_OFFSET 10
#define SURFACE_ENTER 0
#define SURFACE_LEAVE 1
#define SURFACE_PREFERRED_BUFFER_SCALE 2
#define SURFACE_PREFERRED_BUFFER_TRANSFORM 3

#define SHM_CREATE_POOL 0
#define SHM_FORMAT 0
#define SHM_FORMAT_ARGB8888 0
#define SHM_FORMAT_XRGB8888 1

#define SHM_POOL_CREATE_BUFFER 0
#define SHM_POOL_DESTROY 1
#define SHM_POOL_RESIZE 2

#define BUFFER_DESTROY 0
#define BUFFER_RELEASE 0

#define SEAT_GET_POINTER 0
#define SEAT_GET_KEYBOARD 1
#define SEAT_GET_TOUCH 2
#define SEAT_RELEASE 3
#define SEAT_CAPABILITIES 0
#define SEAT_NAME 1
#define SEAT_CAPABILITY_POINTER 1
#define SEAT_CAPABILITY_KEYBOARD 2

#define KEYBOARD_RELEASE 0
#define KEYBOARD_KEYMAP 0
#define KEYBOARD_ENTER 1
#define KEYBOARD_LEAVE 2
#define KEYBOARD_KEY 3
#define KEYBOARD_MODIFIERS 4
#define KEYBOARD_REPEAT_INFO 5
#define KEYBOARD_KEYMAP_FORMAT_XKB_V1 1
#define KEYBOARD_KEY_STATE_PRESSED 1

#define POINTER_SET_CURSOR 0
#define POINTER_RELEASE 1
#define POINTER_ENTER 0
#define POINTER_LEAVE 1
#define POINTER_MOTION 2
#define POINTER_BUTTON 3
#define POINTER_AXIS 4
#define POINTER_FRAME 5
#define POINTER_AXIS_SOURCE 6
#define POINTER_AXIS_STOP 7
#define POINTER_AXIS_DISCRETE 8
#define POINTER_AXIS_VALUE120 9
#define POINTER_BUTTON_STATE_PRESSED 1
#define POINTER_AXIS_VERTICAL 0
#define POINTER_AXIS_SOURCE_FINGER 1
#define POINTER_AXIS_SOURCE_CONTINUOUS 2

#define OUTPUT_RELEASE 0
#define OUTPUT_GEOMETRY 0
#define OUTPUT_MODE 1
#define OUTPUT_DONE 2
#define OUTPUT_SCALE 3
#define OUTPUT_NAME 4
#define OUTPUT_DESCRIPTION 5
#define OUTPUT_MODE_CURRENT 1
#define OUTPUT_SUBPIXEL_HORIZONTAL_RGB 2
#define OUTPUT_SUBPIXEL_HORIZONTAL_BGR 3

#define XDG_WM_BASE_DESTROY 0
#define XDG_WM_BASE_CREATE_POSITIONER 1
#define XDG_WM_BASE_GET_XDG_SURFACE 2
#define XDG_WM_BASE_PONG 3
#define XDG_WM_BASE_PING 0

#define XDG_SURFACE_DESTROY 0
#define XDG_SURFACE_GET_TOPLEVEL 1
#define XDG_SURFACE_GET_POPUP 2
#define XDG_SURFACE_SET_WINDOW_GEOMETRY 3
#define XDG_SURFACE_ACK_CONFIGURE 4
#define XDG_SURFACE_CONFIGURE 0

#define XDG_TOPLEVEL_DESTROY 0
#define XDG_TOPLEVEL_SET_PARENT 1
#define XDG_TOPLEVEL_SET_TITLE 2
#define XDG_TOPLEVEL_SET_APP_ID 3
#define XDG_TOPLEVEL_SET_MAX_SIZE 7
#define XDG_TOPLEVEL_SET_MIN_SIZE 8
#define XDG_TOPLEVEL_SET_FULLSCREEN 11
#define XDG_TOPLEVEL_UNSET_FULLSCREEN 12
#define XDG_TOPLEVEL_CONFIGURE 0
#define XDG_TOPLEVEL_CLOSE 1
#define XDG_TOPLEVEL_CONFIGURE_BOUNDS 2
#define XDG_TOPLEVEL_WM_CAPABILITIES 3
#define XDG_TOPLEVEL_STATE_FULLSCREEN 2
#define XDG_TOPLEVEL_STATE_SUSPENDED 9

#define DATA_OFFER_RECEIVE 1
#define DATA_OFFER_DESTROY 2
#define DATA_OFFER_OFFER 0

#define DATA_SOURCE_OFFER 0
#define DATA_SOURCE_DESTROY 1
#define DATA_SOURCE_SEND 1
#define DATA_SOURCE_CANCELLED 2

#define DATA_DEVICE_SET_SELECTION 1
#define DATA_DEVICE_DATA_OFFER 0
#define DATA_DEVICE_ENTER 1
#define DATA_DEVICE_SELECTION 5

#define DATA_DEVICE_MANAGER_CREATE_DATA_SOURCE 0
#define DATA_DEVICE_MANAGER_GET_DATA_DEVICE 1

#define PRIMARY_MANAGER_CREATE_SOURCE 0
#define PRIMARY_MANAGER_GET_DEVICE 1

#define PRIMARY_DEVICE_SET_SELECTION 0
#define PRIMARY_DEVICE_DATA_OFFER 0
#define PRIMARY_DEVICE_SELECTION 1

#define PRIMARY_OFFER_RECEIVE 0
#define PRIMARY_OFFER_DESTROY 1
#define PRIMARY_OFFER_OFFER 0

#define PRIMARY_SOURCE_OFFER 0
#define PRIMARY_SOURCE_DESTROY 1
#define PRIMARY_SOURCE_SEND 0
#define PRIMARY_SOURCE_CANCELLED 1

#define DMABUF_CREATE_PARAMS 1
#define DMABUF_FORMAT 0
#define DMABUF_MODIFIER 1

#define DMABUF_PARAMS_DESTROY 0
#define DMABUF_PARAMS_ADD 1
#define DMABUF_PARAMS_CREATE_IMMED 3

#define LAYER_SHELL_GET_LAYER_SURFACE 0
#define LAYER_SHELL_DESTROY 1
#define LAYER_OVERLAY 3

#define LAYER_SURFACE_SET_SIZE 0
#define LAYER_SURFACE_SET_ANCHOR 1
#define LAYER_SURFACE_SET_EXCLUSIVE_ZONE 2
#define LAYER_SURFACE_SET_MARGIN 3
#define LAYER_SURFACE_SET_KEYBOARD_INTERACTIVITY 4
#define LAYER_SURFACE_ACK_CONFIGURE 6
#define LAYER_SURFACE_DESTROY 7
#define LAYER_SURFACE_CONFIGURE 0
#define LAYER_SURFACE_CLOSED 1
#define LAYER_ANCHOR_TOP 1
#define LAYER_ANCHOR_BOTTOM 2
#define LAYER_ANCHOR_LEFT 4
#define LAYER_ANCHOR_RIGHT 8
#define LAYER_KEYBOARD_EXCLUSIVE 1

#define REGION_DESTROY 0
#define REGION_ADD 1
#define REGION_SUBTRACT 2

#define SUBCOMPOSITOR_GET_SUBSURFACE 1

#define SUBSURFACE_DESTROY 0
#define SUBSURFACE_SET_POSITION 1
#define SUBSURFACE_PLACE_ABOVE 2
#define SUBSURFACE_PLACE_BELOW 3
#define SUBSURFACE_SET_SYNC 4
#define SUBSURFACE_SET_DESYNC 5

#define PRESENTATION_FEEDBACK 1
#define PRESENTATION_CLOCK_ID 0

#define FEEDBACK_SYNC_OUTPUT 0
#define FEEDBACK_PRESENTED 1
#define FEEDBACK_DISCARDED 2

#define DECORATION_MANAGER_GET_TOPLEVEL_DECORATION 1

#define DECORATION_DESTROY 0
#define DECORATION_SET_MODE 1
#define DECORATION_CONFIGURE 0

#define LOCK_MANAGER_LOCK 1

#define LOCK_DESTROY 0
#define LOCK_GET_LOCK_SURFACE 1
#define LOCK_UNLOCK_AND_DESTROY 2
#define LOCK_LOCKED 0
#define LOCK_FINISHED 1

#define LOCK_SURFACE_DESTROY 0
#define LOCK_SURFACE_ACK_CONFIGURE 1
#define LOCK_SURFACE_CONFIGURE 0

#define CAPTURE_SOURCE_DESTROY 0

#define OUTPUT_CAPTURE_SOURCES_CREATE_SOURCE 0

#define COPY_CAPTURE_CREATE_SESSION 0
#define COPY_CAPTURE_PAINT_CURSORS 1

#define CAPTURE_SESSION_CREATE_FRAME 0
#define CAPTURE_SESSION_DESTROY 1
#define CAPTURE_SESSION_BUFFER_SIZE 0
#define CAPTURE_SESSION_SHM_FORMAT 1
#define CAPTURE_SESSION_DMABUF_DEVICE 2
#define CAPTURE_SESSION_DMABUF_FORMAT 3
#define CAPTURE_SESSION_DONE 4
#define CAPTURE_SESSION_STOPPED 5

#define CAPTURE_FRAME_DESTROY 0
#define CAPTURE_FRAME_ATTACH_BUFFER 1
#define CAPTURE_FRAME_DAMAGE_BUFFER 2
#define CAPTURE_FRAME_CAPTURE 3
#define CAPTURE_FRAME_TRANSFORM 0
#define CAPTURE_FRAME_DAMAGE 1
#define CAPTURE_FRAME_PRESENTATION_TIME 2
#define CAPTURE_FRAME_READY 3
#define CAPTURE_FRAME_FAILED 4

#define CURSOR_SHAPE_MANAGER_GET_POINTER 1

#define CURSOR_SHAPE_DEVICE_DESTROY 0
#define CURSOR_SHAPE_DEVICE_SET_SHAPE 1
#define CURSOR_SHAPE_DEFAULT 1
#define CURSOR_SHAPE_COL_RESIZE 30

enum wayland_kind
{
    Wayland_None,
    Wayland_Display,
    Wayland_Registry,
    Wayland_Callback,
    Wayland_Compositor,
    Wayland_Surface,
    Wayland_Region,
    Wayland_Shm,
    Wayland_ShmPool,
    Wayland_Buffer,
    Wayland_Seat,
    Wayland_Keyboard,
    Wayland_Pointer,
    Wayland_Output,
    Wayland_XdgWmBase,
    Wayland_XdgSurface,
    Wayland_XdgToplevel,
    Wayland_LayerShell,
    Wayland_LayerSurface,
    Wayland_DataDeviceManager,
    Wayland_DataDevice,
    Wayland_DataOffer,
    Wayland_DataSource,
    Wayland_PrimaryManager,
    Wayland_PrimaryDevice,
    Wayland_PrimaryOffer,
    Wayland_PrimarySource,
    Wayland_Dmabuf,
    Wayland_DmabufParams,
    Wayland_Subcompositor,
    Wayland_Subsurface,
    Wayland_Presentation,
    Wayland_Feedback,
    Wayland_DecorationManager,
    Wayland_Decoration,
    Wayland_LockManager,
    Wayland_Lock,
    Wayland_LockSurface,
    Wayland_OutputCaptureSources,
    Wayland_CaptureSource,
    Wayland_CopyCapture,
    Wayland_CaptureSession,
    Wayland_CaptureFrame,
    Wayland_CursorShapeManager,
    Wayland_CursorShapeDevice,
};

struct wayland_message
{
    uint32_t Object;
    uint32_t Opcode;
    uint32_t Kind;
    void*    Data;
    uint8_t* At;
    uint8_t* End;
    bool     Bad;
};

struct wayland
{
    int      Fd;
    bool     Failed;
    uint32_t NextId;
    uint32_t FreeCount;
    uint32_t OutSize;
    uint32_t OutFdCount;
    uint32_t InStart;
    uint32_t InSize;
    uint32_t InFdCount;
    uint8_t  Out[WAYLAND_OUT_SIZE];
    int      OutFds[WAYLAND_MAX_FDS];
    uint8_t  In[WAYLAND_IN_SIZE];
    int      InFds[WAYLAND_MAX_FDS * 4];
    uint32_t Free[WAYLAND_MAX_OBJECTS];
    uint16_t Kinds[WAYLAND_MAX_OBJECTS];
    void*    Datas[WAYLAND_MAX_OBJECTS];
    uint16_t ServerKinds[WAYLAND_MAX_SERVER_OBJECTS];
    void*    ServerDatas[WAYLAND_MAX_SERVER_OBJECTS];
};

static bool
WaylandConnect(wayland* W, const char* Name)
{
    W->Fd = -1;
    W->NextId = 2;
    W->Kinds[1] = Wayland_Display;
    if (!Name)
        Name = getenv("WAYLAND_DISPLAY");

    if (!Name)
        Name = "wayland-0";

    sockaddr_un Address{};
    Address.sun_family = AF_UNIX;
    int Length = 0;
    if (Name[0] == '/') {
        Length = snprintf(Address.sun_path, sizeof(Address.sun_path), "%s", Name);
    } else {
        char* Runtime = getenv("XDG_RUNTIME_DIR");
        if (!Runtime)
            return false;

        Length = snprintf(Address.sun_path, sizeof(Address.sun_path), "%s/%s", Runtime, Name);
    }

    if (Length < 0 || (size_t)Length >= sizeof(Address.sun_path))
        return false;

    W->Fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (W->Fd < 0)
        return false;

    if (connect(W->Fd, (sockaddr*)&Address, sizeof(Address)) < 0) {
        close(W->Fd);
        W->Fd = -1;
        return false;
    }

    return true;
}

static bool
WaylandFlush(wayland* W)
{
    uint32_t Sent = 0;

    while (Sent < W->OutSize && !W->Failed) {
        ssize_t Written = WaylandSendBytes(W->Fd, W->Out + Sent, W->OutSize - Sent, W->OutFds, W->OutFdCount, 0);
        if (Written < 0 && errno == EINTR)
            continue;

        if (Written <= 0) {
            W->Failed = true;
            break;
        }

        for (uint32_t i = 0; i < W->OutFdCount; ++i)
            close(W->OutFds[i]);

        W->OutFdCount = 0;
        Sent += (uint32_t)Written;
    }

    for (uint32_t i = 0; i < W->OutFdCount; ++i)
        close(W->OutFds[i]);

    W->OutFdCount = 0;
    W->OutSize = 0;
    return !W->Failed;
}

static void
WaylandSubmit(wayland* W, wayland_buffer* Buffer)
{
    if (Buffer->Overflow) {
        LOG("wayland: command buffer overflow");
        W->Failed = true;
    }

    if (!W->Failed &&
        (W->OutSize + Buffer->Size > WAYLAND_OUT_SIZE || W->OutFdCount + Buffer->FdCount > WAYLAND_MAX_FDS))
        WaylandFlush(W);

    for (uint32_t i = 0; i < Buffer->FdCount && !W->Failed; ++i) {
        int Fd = fcntl(Buffer->Fds[i], F_DUPFD_CLOEXEC, 0);
        if (Fd < 0) {
            W->Failed = true;
            break;
        }

        W->OutFds[W->OutFdCount++] = Fd;
    }

    if (!W->Failed && Buffer->Size) {
        memcpy(W->Out + W->OutSize, Buffer->Region.Begin, Buffer->Size);
        W->OutSize += Buffer->Size;
    }

    WaylandDiscard(Buffer);
}

static uint32_t
WaylandNew(wayland* W, uint32_t Kind, void* Data)
{
    uint32_t Id = W->FreeCount ? W->Free[--W->FreeCount] : W->NextId++;
    if (Id >= WAYLAND_MAX_OBJECTS) {
        LOG("wayland: out of object ids");
        W->Failed = true;
        return 0;
    }

    W->Kinds[Id] = (uint16_t)Kind;
    W->Datas[Id] = Data;
    return Id;
}

static void
WaylandAdopt(wayland* W, uint32_t Id, uint32_t Kind, void* Data)
{
    if (Id < WAYLAND_SERVER_ID || Id - WAYLAND_SERVER_ID >= WAYLAND_MAX_SERVER_OBJECTS) {
        W->Failed = true;
        return;
    }

    W->ServerKinds[Id - WAYLAND_SERVER_ID] = (uint16_t)Kind;
    W->ServerDatas[Id - WAYLAND_SERVER_ID] = Data;
}

static void
WaylandDestroy(wayland* W, uint32_t Id)
{
    if (Id >= WAYLAND_SERVER_ID && Id - WAYLAND_SERVER_ID < WAYLAND_MAX_SERVER_OBJECTS) {
        W->ServerKinds[Id - WAYLAND_SERVER_ID] = Wayland_None;
        W->ServerDatas[Id - WAYLAND_SERVER_ID] = nullptr;
        return;
    }

    if (Id && Id < WAYLAND_MAX_OBJECTS) {
        W->Kinds[Id] |= WAYLAND_DEAD;
        W->Datas[Id] = nullptr;
    }
}

static uint32_t
WaylandSync(wayland* W, wayland_buffer* Cmd)
{
    uint32_t Callback = WaylandNew(W, Wayland_Callback, nullptr);
    WAYLAND_PUSH(Cmd, 1, DISPLAY_SYNC, WIRE_UINT(Callback));
    return Callback;
}

static uint32_t
WaylandBind(wayland* W, wayland_buffer* Cmd, uint32_t Registry, uint32_t Name, const char* Interface, uint32_t Version,
            uint32_t Kind, void* Data)
{
    uint32_t Id = WaylandNew(W, Kind, Data);
    WAYLAND_PUSH(Cmd, Registry, REGISTRY_BIND, WIRE_UINT(Name), WIRE_STRING(Interface), WIRE_UINT(Version), WIRE_UINT(Id));
    return Id;
}

static bool
WaylandRead(wayland* W)
{
    if (W->InStart) {
        memmove(W->In, W->In + W->InStart, W->InSize - W->InStart);
        W->InSize -= W->InStart;
        W->InStart = 0;
    }

    iovec Vector{W->In + W->InSize, sizeof(W->In) - W->InSize};
    uint8_t Control[CMSG_SPACE(sizeof(int) * WAYLAND_MAX_FDS)];
    msghdr Message{};
    Message.msg_iov = &Vector;
    Message.msg_iovlen = 1;
    Message.msg_control = Control;
    Message.msg_controllen = sizeof(Control);
    ssize_t Received = recvmsg(W->Fd, &Message, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
    if (Received < 0 && (errno == EAGAIN || errno == EINTR))
        return true;

    if (Received <= 0) {
        W->Failed = true;
        return false;
    }

    W->InSize += (uint32_t)Received;
    for (cmsghdr* Header = CMSG_FIRSTHDR(&Message); Header; Header = CMSG_NXTHDR(&Message, Header)) {
        if (Header->cmsg_level != SOL_SOCKET || Header->cmsg_type != SCM_RIGHTS)
            continue;

        int* Fds = (int*)CMSG_DATA(Header);
        uint32_t Count = (uint32_t)((Header->cmsg_len - CMSG_LEN(0)) / sizeof(int));
        for (uint32_t i = 0; i < Count; ++i) {
            int Fd = Fds[i];
            if (W->InFdCount == COUNT(W->InFds)) {
                close(Fd);
                W->Failed = true;
                continue;
            }

            W->InFds[W->InFdCount++] = Fd;
        }
    }

    if (Message.msg_flags & MSG_CTRUNC)
        W->Failed = true;

    return !W->Failed;
}

static uint32_t
WaylandUint(wayland_message* M)
{
    if (M->End - M->At < 4) {
        M->Bad = true;
        return 0;
    }

    uint32_t Value = *(uint32_t*)M->At;
    M->At += 4;
    return Value;
}

static int32_t
WaylandInt(wayland_message* M)
{
    return (int32_t)WaylandUint(M);
}

static double
WaylandFixed(wayland_message* M)
{
    return WaylandInt(M) / 256.0;
}

static void*
WaylandArray(wayland_message* M, uint32_t* Size)
{
    *Size = WaylandUint(M);
    if (*Size > (uint32_t)(M->End - M->At)) {
        M->Bad = true;
        *Size = 0;
        return nullptr;
    }

    void* Bytes = M->At;
    M->At += WaylandAlign(*Size);
    if (M->At > M->End)
        M->At = M->End;

    return Bytes;
}

static char*
WaylandString(wayland_message* M)
{
    uint32_t Size = 0;
    char* Text = (char*)WaylandArray(M, &Size);
    if (!Size || Text[Size - 1]) {
        M->Bad = M->Bad || Size;
        return nullptr;
    }

    return Text;
}

static int
WaylandFd(wayland* W)
{
    if (!W->InFdCount)
        return -1;

    int Fd = W->InFds[0];
    --W->InFdCount;
    memmove(W->InFds, W->InFds + 1, W->InFdCount * sizeof(int));
    return Fd;
}

static uint32_t
WaylandEventFds(uint32_t Kind, uint32_t Opcode)
{
    if (Kind == Wayland_Keyboard && Opcode == KEYBOARD_KEYMAP)
        return 1;

    if (Kind == Wayland_DataSource && Opcode == DATA_SOURCE_SEND)
        return 1;

    if (Kind == Wayland_PrimarySource && Opcode == PRIMARY_SOURCE_SEND)
        return 1;

    return 0;
}

static bool
WaylandNextMessage(wayland* W, wayland_message* M)
{
    if (W->Failed || W->InSize - W->InStart < 8)
        return false;

    uint8_t* Start = W->In + W->InStart;
    uint32_t* Header = (uint32_t*)Start;
    uint32_t Size = Header[1] >> 16;
    if (Size < 8 || (Size & 3) || Size > sizeof(W->In)) {
        LOG("wayland: bad message size %u", Size);
        W->Failed = true;
        return false;
    }

    if (W->InSize - W->InStart < Size)
        return false;

    W->InStart += Size;
    *M = wayland_message{};
    M->Object = Header[0];
    M->Opcode = Header[1] & 0xffff;
    M->At = Start + 8;
    M->End = Start + Size;
    if (M->Object < WAYLAND_MAX_OBJECTS) {
        M->Kind = W->Kinds[M->Object];
        M->Data = W->Datas[M->Object];
    } else if (M->Object >= WAYLAND_SERVER_ID && M->Object - WAYLAND_SERVER_ID < WAYLAND_MAX_SERVER_OBJECTS) {
        M->Kind = W->ServerKinds[M->Object - WAYLAND_SERVER_ID];
        M->Data = W->ServerDatas[M->Object - WAYLAND_SERVER_ID];
    }

    return true;
}

static bool
WaylandNext(wayland* W, wayland_message* M)
{
    while (WaylandNextMessage(W, M)) {
        if (M->Kind == Wayland_Display && M->Opcode == DISPLAY_ERROR) {
            uint32_t Object = WaylandUint(M);
            uint32_t Code = WaylandUint(M);
            char* Text = WaylandString(M);
            LOG("wayland: error on object %u code %u: %s", Object, Code, Text ? Text : "");
            W->Failed = true;
            return false;
        }

        if (M->Kind == Wayland_Display && M->Opcode == DISPLAY_DELETE_ID) {
            uint32_t Id = WaylandUint(M);
            if (Id > 1 && Id < WAYLAND_MAX_OBJECTS && W->Kinds[Id]) {
                W->Kinds[Id] = Wayland_None;
                W->Datas[Id] = nullptr;
                W->Free[W->FreeCount++] = Id;
            }
            continue;
        }

        if (M->Kind & WAYLAND_DEAD) {
            for (uint32_t i = WaylandEventFds(M->Kind & ~WAYLAND_DEAD, M->Opcode); i; --i) {
                int Fd = WaylandFd(W);
                if (Fd >= 0)
                    close(Fd);
            }
            continue;
        }

        if (M->Kind == Wayland_None)
            continue;

        return true;
    }

    return false;
}
