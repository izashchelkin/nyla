static bool
ProfileEndpointValid(profile_store* Store, const char* Endpoint)
{
    size_t Prefix = strlen(Store->EndpointDirectory);
    size_t Size = strlen(Endpoint);

    return Prefix && Size > Prefix + 1 && Size < PROFILE_ENDPOINT_CAPACITY &&
           !strncmp(Endpoint, Store->EndpointDirectory, Prefix) && Endpoint[Prefix] == '-' &&
           ProfileNameValid(Endpoint + Prefix + 1);
}

static bool
InitProfileStore(profile_store* Store, backend_profile* Profile, const char* Name, const char* Endpoint)
{
    if (!ProfileNameValid(Name))
        return false;

    profile_store Target{};
    backend_profile Selected{};
    if (!UserDirectory(Target.Directory, sizeof(Target.Directory)) ||
        !PipePrefix(Target.EndpointDirectory, sizeof(Target.EndpointDirectory)))
        return false;

    int Size = snprintf(Selected.Endpoint, sizeof(Selected.Endpoint), "%s-%s", Target.EndpointDirectory, Name);
    if (Size <= 0 || (uint32_t)Size >= sizeof(Selected.Endpoint))
        return false;

    if (Endpoint) {
        if (!ProfileEndpointValid(&Target, Endpoint))
            return false;

        snprintf(Selected.Endpoint, sizeof(Selected.Endpoint), "%s", Endpoint);
    }

    snprintf(Selected.Name, sizeof(Selected.Name), "%s", Endpoint ? "default" : Name);
    *Store = Target;
    *Profile = Selected;

    return true;
}

static bool
PrepareProfileStore(profile_store* Store)
{
    char Root[256];

    return UserDirectory(Root, sizeof(Root)) && PrivateDirectory(Root) && PrivateDirectory(Store->Directory);
}

static bool
ProfilePath(profile_store* Store, const char* Name, wchar_t* Path, uint32_t Capacity)
{
    if (!ProfileNameValid(Name))
        return false;

    char Bytes[512];
    int Size = snprintf(Bytes, sizeof(Bytes), "%s\\%s.profile", Store->Directory, Name);

    return Size > 0 && (uint32_t)Size < sizeof(Bytes) && WideText(Bytes, Path, Capacity);
}

static bool
SaveProfile(profile_store* Store, backend_profile* Profile, bool Exclusive)
{
    wchar_t Path[512];
    private_security* Security = PrivateSecurity();
    if (!ProfileEndpointValid(Store, Profile->Endpoint) || !ProfilePath(Store, Profile->Name, Path, COUNT(Path)) || !Security)
        return false;

    HANDLE File = CreateFileW(Path, GENERIC_WRITE | READ_CONTROL | FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              &Security->Attributes, Exclusive ? CREATE_NEW : OPEN_ALWAYS, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (File == INVALID_HANDLE_VALUE)
        return false;

    DWORD Size = (DWORD)strlen(Profile->Endpoint);
    DWORD Written = 0;
    bool Ok = PrivateFile(File, false) && WriteFile(File, Profile->Endpoint, Size, &Written, nullptr) &&
              Written == Size && SetEndOfFile(File);
    CloseHandle(File);

    return Ok;
}

static bool
CreateProfile(profile_store* Store, const char* Name, backend_profile* Profile)
{
    if (!ProfileNameValid(Name))
        return false;

    backend_profile Created{};
    snprintf(Created.Name, sizeof(Created.Name), "%s", Name);
    int Size = snprintf(Created.Endpoint, sizeof(Created.Endpoint), "%s-%s", Store->EndpointDirectory, Name);
    if (Size <= 0 || (uint32_t)Size >= sizeof(Created.Endpoint) || !SaveProfile(Store, &Created, true))
        return false;

    *Profile = Created;

    return true;
}

static bool
ReadProfile(profile_store* Store, const char* Name, backend_profile* Profile)
{
    wchar_t Path[512];
    if (!ProfilePath(Store, Name, Path, COUNT(Path)))
        return false;

    HANDLE File = CreateFileW(Path, GENERIC_READ | READ_CONTROL, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (File == INVALID_HANDLE_VALUE)
        return false;

    backend_profile Loaded{};
    LARGE_INTEGER Size{};
    DWORD Read = 0;
    bool Ok = PrivateFile(File, false) && GetFileSizeEx(File, &Size) && Size.QuadPart > 0 &&
              Size.QuadPart < sizeof(Loaded.Endpoint) &&
              ReadFile(File, Loaded.Endpoint, (DWORD)Size.QuadPart, &Read, nullptr) && Read == Size.QuadPart;
    CloseHandle(File);
    if (!Ok || memchr(Loaded.Endpoint, 0, Read) || !ProfileEndpointValid(Store, Loaded.Endpoint))
        return false;

    snprintf(Loaded.Name, sizeof(Loaded.Name), "%s", Name);
    *Profile = Loaded;

    return true;
}

static void
RefreshProfiles(profile_store* Store, backend_profile* Items, uint8_t* Count, uint32_t Capacity)
{
    DASSERT(*Count <= Capacity && Capacity <= PROFILE_CAPACITY);
    char Pattern[512];
    snprintf(Pattern, sizeof(Pattern), "%s\\*.profile", Store->Directory);
    wchar_t Wide[512];
    if (!WideText(Pattern, Wide, COUNT(Wide)))
        return;

    WIN32_FIND_DATAW Entry{};
    HANDLE Search = FindFirstFileW(Wide, &Entry);
    if (Search == INVALID_HANDLE_VALUE)
        return;

    do {
        if (*Count == Capacity)
            break;

        char Name[PROFILE_NAME_CAPACITY + 8];
        int Size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, Entry.cFileName, -1, Name, sizeof(Name), nullptr, nullptr);
        if (Size <= 9 || strcmp(Name + Size - 9, ".profile"))
            continue;

        Name[Size - 9] = 0;
        bool Found = false;
        for (uint32_t i = 0; i < *Count; ++i)
            Found |= !_stricmp(Items[i].Name, Name);

        backend_profile Profile{};
        if (!Found && ReadProfile(Store, Name, &Profile))
            Items[(*Count)++] = Profile;
    } while (FindNextFileW(Search, &Entry));

    FindClose(Search);
}

static bool
SettingPath(profile_store* Store, const char* Name, wchar_t* Path, uint32_t Capacity)
{
    char Bytes[512];
    int Size = snprintf(Bytes, sizeof(Bytes), "%s\\%s", Store->Directory, Name);

    return Size > 0 && (uint32_t)Size < sizeof(Bytes) && WideText(Bytes, Path, Capacity);
}

static bool
SaveSetting(profile_store* Store, const char* Name, const char* Value)
{
    wchar_t Path[512];
    if (!SettingPath(Store, Name, Path, COUNT(Path)))
        return false;

    if (!Value)
        return DeleteFileW(Path) || GetLastError() == ERROR_FILE_NOT_FOUND;

    private_security* Security = PrivateSecurity();
    if (!Security)
        return false;

    HANDLE File = CreateFileW(Path, GENERIC_WRITE | READ_CONTROL | FILE_READ_ATTRIBUTES, FILE_SHARE_READ, &Security->Attributes,
                              CREATE_ALWAYS, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (File == INVALID_HANDLE_VALUE)
        return false;

    DWORD Size = (DWORD)strlen(Value);
    DWORD Written = 0;
    bool Ok = WriteFile(File, Value, Size, &Written, nullptr) && Written == Size;
    CloseHandle(File);

    return Ok;
}
