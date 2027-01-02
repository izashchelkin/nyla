static bool
UserSettingsDirectory(char* Directory, uint32_t Capacity)
{
    passwd* User = getpwuid(getuid());
    if (!User || !User->pw_dir)
        return false;

    int Size = snprintf(Directory, Capacity, "%s/.config/nyla-term", User->pw_dir);

    return Size > 0 && (uint32_t)Size < Capacity;
}

static bool
SettingsDirectory(const char* Endpoint, char* Directory, uint32_t Capacity)
{
    const char* Slash = strrchr(Endpoint, '/');
    if (!Slash || Slash == Endpoint)
        return false;

    uint32_t Size = (uint32_t)(Slash - Endpoint);
    char Default[64];
    DefaultEndpointDirectory(Default, sizeof(Default));
    if (Size == strlen(Default) && !memcmp(Endpoint, Default, Size))
        return UserSettingsDirectory(Directory, Capacity);

    if (Size >= Capacity)
        return false;

    memcpy(Directory, Endpoint, Size);
    Directory[Size] = 0;

    return true;
}

static uint32_t
ReadSettingFile(const char* Directory, const char* Name, char* Value, uint32_t Capacity)
{
    char Path[512];
    snprintf(Path, sizeof(Path), "%s/%s", Directory, Name);

    int Fd = open(Path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (Fd < 0)
        return 0;

    ssize_t Count = read(Fd, Value, Capacity);
    close(Fd);

    return Count > 0 && (uint32_t)Count < Capacity ? (uint32_t)Count : 0;
}

static int
CreateSocket()
{
    int Fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (Fd < 0)
        return -1;

    if (fcntl(Fd, F_SETFD, FD_CLOEXEC) < 0) {
        close(Fd);

        return -1;
    }

    return Fd;
}

static bool
SetNonblocking(int Fd)
{
    int Flags = fcntl(Fd, F_GETFL);

    return Flags >= 0 && fcntl(Fd, F_SETFL, Flags | O_NONBLOCK) == 0;
}

static bool
SocketAddress(sockaddr_un* Address, const char* Path)
{
    if (!Path[0]) {
        errno = ENAMETOOLONG;

        return false;
    }

    if (strlen(Path) >= sizeof(Address->sun_path)) {
        errno = ENAMETOOLONG;

        return false;
    }

    Address->sun_family = AF_UNIX;
    memcpy(Address->sun_path, Path, strlen(Path) + 1);

    return true;
}
