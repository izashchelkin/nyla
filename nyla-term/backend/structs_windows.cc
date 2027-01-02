typedef HRESULT(WINAPI* conpty_create)(COORD, HANDLE, HANDLE, DWORD, HPCON*);
typedef HRESULT(WINAPI* conpty_resize)(HPCON, COORD);
typedef void(WINAPI* conpty_close)(HPCON);
typedef HRESULT(WINAPI* conpty_release)(HPCON);

struct conpty_api
{
    conpty_create  Create;
    conpty_resize  Resize;
    conpty_close   Close;
    conpty_release Release;
};

struct pty
{
    conpty_api*     Conpty;
    HPCON           Console;
    HANDLE          Process;
    HANDLE          Job;
    HANDLE          Input;
    HANDLE          Output;
    backend_work    Work;
    backend_pipe_io Read;
    backend_pipe_io Write;
    bool            Eof;
    uint8_t*        Pending;
    uint32_t        Begin;
    uint32_t        End;
};

struct backend_listener_transport
{
    intptr_t     Fd;
    backend_work Work;
    backend_io   Connect;
    wchar_t      Path[256];
    bool         Bound;
};

struct backend_channel
{
    intptr_t        Fd;
    backend_work    Work;
    backend_pipe_io Read;
    backend_pipe_io Write;
    uint64_t        WireHandle;
    uint32_t        WireSent;
    uint32_t        Sent;
    uint16_t        Received;
    bool            ReplyPending;

    request*             Request;
    term_command_buffer* Reply;
};

struct backend_transport
{
    backend_iocp               Iocp;
    conpty_api                 Conpty;
    backend_listener_transport Listener;
    backend_channel            Channels[MAX_CONNECTIONS];
};
