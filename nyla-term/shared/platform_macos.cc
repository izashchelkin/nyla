#define SHELL_UTF8_LOCALE "UTF-8"
#define SHARED_SEND_RETRY_EMSGSIZE true

static void
DefaultEndpointDirectory(char* Directory, uint32_t Capacity)
{
    snprintf(Directory, Capacity, "/tmp/nyla-term-%lu", (unsigned long)getuid());
}
