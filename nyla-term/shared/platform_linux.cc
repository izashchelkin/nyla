#define SHELL_UTF8_LOCALE "C.UTF-8"
#define SHARED_SEND_RETRY_EMSGSIZE false

static void
DefaultEndpointDirectory(char* Directory, uint32_t Capacity)
{
    snprintf(Directory, Capacity, "/run/user/%lu/nyla-term", (unsigned long)getuid());
}
