static bool
ProfileEndpointValid(profile_store* Store, const char* Endpoint)
{
    size_t Size = strlen(Endpoint);
    size_t DirectorySize = strlen(Store->EndpointDirectory);
    if (!DirectorySize)
        return false;

    if (Size <= DirectorySize + 1 || Size >= sizeof(sockaddr_un::sun_path))
        return false;

    if (strncmp(Endpoint, Store->EndpointDirectory, DirectorySize))
        return false;

    if (Endpoint[DirectorySize] != '/')
        return false;

    const char* Name = Endpoint + DirectorySize + 1;

    return !strchr(Name, '/') && strcmp(Name, ".") && strcmp(Name, "..");
}

static bool
InitProfileStore(profile_store* Store, backend_profile* Profile, const char* Name, const char* Endpoint)
{
    if (!ProfileNameValid(Name))
        return false;

    profile_store Target{};
    backend_profile Selected{};

    if (Endpoint) {
        size_t Size = strlen(Endpoint);
        const char* Slash = strrchr(Endpoint, '/');
        if (!Slash || Slash == Endpoint)
            return false;

        if (Size >= sizeof(sockaddr_un::sun_path))
            return false;

        memcpy(Selected.Endpoint, Endpoint, Size + 1);
        memcpy(Target.EndpointDirectory, Endpoint, (size_t)(Slash - Endpoint));
        if (!SettingsDirectory(Endpoint, Target.Directory, sizeof(Target.Directory)))
            return false;
    } else {
        DefaultEndpointDirectory(Target.EndpointDirectory, sizeof(Target.EndpointDirectory));
        snprintf(Selected.Endpoint, sizeof(Selected.Endpoint), "%s/%s.socket", Target.EndpointDirectory, Name);
        if (!UserSettingsDirectory(Target.Directory, sizeof(Target.Directory)))
            return false;
    }

    char Parent[sizeof(Target.Directory)];
    snprintf(Parent, sizeof(Parent), "%s", Target.Directory);
    char* Last = strrchr(Parent, '/');
    if (Last && Last != Parent) {
        *Last = 0;
        mkdir(Parent, 0700);
    }

    if (!ProfileEndpointValid(&Target, Selected.Endpoint))
        return false;

    snprintf(Selected.Name, sizeof(Selected.Name), "%s", Endpoint ? "default" : Name);
    *Store = Target;
    *Profile = Selected;

    return true;
}

static bool
PrivateDirectory(const char* Path)
{
    if (mkdir(Path, 0700) < 0 && errno != EEXIST)
        return false;

    struct stat Info{};

    return lstat(Path, &Info) == 0 && S_ISDIR(Info.st_mode) && Info.st_uid == getuid() && !(Info.st_mode & 077);
}

static bool
PrepareProfileStore(profile_store* Store)
{
    return PrivateDirectory(Store->Directory) && PrivateDirectory(Store->EndpointDirectory);
}

static bool
SaveProfile(profile_store* Store, backend_profile* Profile, bool Exclusive)
{
    if (!ProfileNameValid(Profile->Name))
        return false;

    if (!ProfileEndpointValid(Store, Profile->Endpoint))
        return false;

    char Path[512];
    snprintf(Path, sizeof(Path), "%s/%s.profile", Store->Directory, Profile->Name);

    int Fd = open(Path, O_WRONLY | O_CREAT | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK | (Exclusive ? O_EXCL : 0), 0600);
    if (Fd < 0)
        return false;

    struct stat Info{};
    bool Ok = fstat(Fd, &Info) == 0 && S_ISREG(Info.st_mode) && Info.st_uid == getuid() && !(Info.st_mode & 077);
    size_t Size = strlen(Profile->Endpoint);
    size_t Written = 0;

    while (Ok && Written < Size) {
        ssize_t Count = pwrite(Fd, Profile->Endpoint + Written, Size - Written, Written);
        if (Count < 0 && errno == EINTR)
            continue;

        Ok = Count > 0;
        if (Ok)
            Written += (size_t)Count;
    }

    if (Ok)
        Ok = ftruncate(Fd, Size) == 0;

    close(Fd);

    return Ok;
}

static bool
CreateProfile(profile_store* Store, const char* Name, backend_profile* Profile)
{
    if (!ProfileNameValid(Name))
        return false;

    backend_profile Created{};
    snprintf(Created.Name, sizeof(Created.Name), "%s", Name);

    int Size = snprintf(Created.Endpoint, sizeof(Created.Endpoint), "%s/%s.socket", Store->EndpointDirectory, Name);
    if (Size < 0 || (size_t)Size >= sizeof(Created.Endpoint))
        return false;

    if (!SaveProfile(Store, &Created, true))
        return false;

    *Profile = Created;

    return true;
}

static bool
ReadProfile(profile_store* Store, const char* Name, backend_profile* Profile)
{
    if (!ProfileNameValid(Name))
        return false;

    char Path[512];
    snprintf(Path, sizeof(Path), "%s/%s.profile", Store->Directory, Name);

    int Fd = open(Path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (Fd < 0)
        return false;

    struct stat Info{};
    bool Ok = fstat(Fd, &Info) == 0 && S_ISREG(Info.st_mode) && Info.st_uid == getuid() && !(Info.st_mode & 077) &&
              Info.st_size > 0 && Info.st_size < (off_t)sizeof(sockaddr_un::sun_path);

    backend_profile Loaded{};
    size_t Received = 0;

    while (Ok && Received < (size_t)Info.st_size) {
        ssize_t Count = read(Fd, Loaded.Endpoint + Received, (size_t)Info.st_size - Received);
        if (Count < 0 && errno == EINTR)
            continue;

        Ok = Count > 0;
        if (Ok)
            Received += (size_t)Count;
    }

    close(Fd);

    if (!Ok)
        return false;

    if (memchr(Loaded.Endpoint, 0, Received))
        return false;

    if (!ProfileEndpointValid(Store, Loaded.Endpoint))
        return false;

    snprintf(Loaded.Name, sizeof(Loaded.Name), "%s", Name);
    *Profile = Loaded;

    return true;
}

static void
RefreshProfiles(profile_store* Store, backend_profile* Items, uint8_t* Count, uint32_t Capacity)
{
    DASSERT(*Count <= Capacity && Capacity <= PROFILE_CAPACITY);

    DIR* Directory = opendir(Store->Directory);
    if (!Directory)
        return;

    while (*Count < Capacity) {
        dirent* Entry = readdir(Directory);
        if (!Entry)
            break;

        size_t Size = strlen(Entry->d_name);
        if (Size <= 8 || Size - 8 >= PROFILE_NAME_CAPACITY)
            continue;

        if (strcmp(Entry->d_name + Size - 8, ".profile"))
            continue;

        char Name[PROFILE_NAME_CAPACITY];
        memcpy(Name, Entry->d_name, Size - 8);
        Name[Size - 8] = 0;

        bool Found = false;

        for (uint32_t i = 0; i < *Count; ++i)
            Found |= !strcmp(Items[i].Name, Name);

        backend_profile Profile{};

        if (!Found && ReadProfile(Store, Name, &Profile))
            Items[(*Count)++] = Profile;
    }

    closedir(Directory);
}

static bool
SaveSetting(profile_store* Store, const char* Name, const char* Value)
{
    char Path[512];
    snprintf(Path, sizeof(Path), "%s/%s", Store->Directory, Name);
    if (!Value)
        return !unlink(Path) || errno == ENOENT;

    int Fd = open(Path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600);
    if (Fd < 0)
        return false;

    size_t Size = strlen(Value);
    bool Ok = write(Fd, Value, Size) == (ssize_t)Size;
    close(Fd);

    return Ok;
}
