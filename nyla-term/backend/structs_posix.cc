struct pty
{
    int      Fd;
    pid_t    Pid;
    bool     Eof;
    uint8_t* Pending;
    uint32_t Begin;
    uint32_t End;
};

struct backend_listener_transport
{
    int  Fd;
    bool Bound;
};

struct backend_channel
{
    int      Fd;
    uint32_t Sent;
    uint16_t Received;
    bool     ReplyPending;

    request*             Request;
    term_command_buffer* Reply;
};

struct backend_transport
{
    backend_listener_transport Listener;
    backend_channel            Channels[MAX_CONNECTIONS];
};
