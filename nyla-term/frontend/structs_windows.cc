struct connection_transport
{
    HANDLE   Pipe;
    HANDLE   Server;
    pipe_io  Read;
    pipe_io  Write;
    uint64_t SharedHandle;
    uint32_t HandleBytes;
};
