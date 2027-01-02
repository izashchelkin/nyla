struct connection_transport
{
    HANDLE   Pipe;
    HANDLE   Server;
    pipe_io  Read;
    pipe_io  Write;
    uint64_t SharedHandle;
    uint32_t HandleBytes;
};

struct frontend_native_input
{
    uint16_t Surrogate;
    bool     Suppressed[512];
    bool     Alt[512];
    int32_t  Wheel;
    WNDPROC  PreviousProc;
};
