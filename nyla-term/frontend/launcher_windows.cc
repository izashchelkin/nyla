#define LAUNCH_PATH_CAPACITY 4096u

static void
InitLauncher()
{
    HANDLE Output = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE Error = GetStdHandle(STD_ERROR_HANDLE);
    bool HasOutput = Output && Output != INVALID_HANDLE_VALUE && GetFileType(Output) != FILE_TYPE_UNKNOWN;
    bool HasError = Error && Error != INVALID_HANDLE_VALUE && GetFileType(Error) != FILE_TYPE_UNKNOWN;
    if ((HasOutput && HasError) || !AttachConsole(ATTACH_PARENT_PROCESS))
        return;

    FILE* File = nullptr;
    if (HasOutput) {
        SetStdHandle(STD_OUTPUT_HANDLE, Output);
    } else {
        freopen_s(&File, "CONOUT$", "w", stdout);
    }

    if (HasError) {
        SetStdHandle(STD_ERROR_HANDLE, Error);
    } else {
        freopen_s(&File, "CONOUT$", "w", stderr);
    }
}

static void
StartupPause()
{
    Sleep(10);
}

static bool
BackendFilePath(const char* Endpoint, const char* Extension, char* Path, uint32_t Capacity)
{
    char Directory[256];
    if (!UserDirectory(Directory, sizeof(Directory)) || !PrivateDirectory(Directory))
        return false;

    char Normalized[PROFILE_ENDPOINT_CAPACITY];
    snprintf(Normalized, sizeof(Normalized), "%s", Endpoint);
    for (char* At = Normalized; *At; ++At) {
        if (*At >= 'A' && *At <= 'Z')
            *At += 'a' - 'A';
    }

    uint64_t Hash = PathHash((uint8_t*)Normalized, (uint32_t)strlen(Normalized));
    int Size = snprintf(Path, Capacity, "%s\\backend-%016llx.%s", Directory, (unsigned long long)Hash, Extension);

    return Size > 0 && (uint32_t)Size < Capacity;
}

static bool
BackendLogPath(const char* Endpoint, char* Path, uint32_t Capacity)
{
    return BackendFilePath(Endpoint, "log", Path, Capacity);
}

static intptr_t
LockBackend(const char* Endpoint, bool Wait)
{
    char Path[512];
    wchar_t Wide[512];
    private_security* Security = PrivateSecurity();
    if (!BackendFilePath(Endpoint, "lock", Path, sizeof(Path)) || !WidePath(Path, Wide, COUNT(Wide)) || !Security) {
        errno = EACCES;

        return -1;
    }

    for (;;) {
        HANDLE Lock = CreateFileW(Wide, GENERIC_READ | GENERIC_WRITE | DELETE | READ_CONTROL, 0, &Security->Attributes,
                                  OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (Lock != INVALID_HANDLE_VALUE) {
            if (PrivateFile(Lock, false))
                return (intptr_t)Lock;

            CloseHandle(Lock);
            errno = EACCES;

            return -1;
        }

        WindowsError(GetLastError());
        if (!Wait || errno != EAGAIN)
            return -1;

        StartupPause();
    }
}

static void
CloseBackendLock(intptr_t Lock)
{
    CloseHandle((HANDLE)Lock);
}

static bool
RemoveStaleSocket(const char* Endpoint)
{
    return true;
}

static bool
StartBackend(alloc* Scratch, const char* Endpoint, const char* Command, intptr_t Lock)
{
    wchar_t* Executable = PUSH_ALLOC_UNINITIALIZED(Scratch, wchar_t, LAUNCH_PATH_CAPACITY);
    char LogPath[512];
    wchar_t LogWide[512];
    private_security* Security = PrivateSecurity();
    if (!SiblingPath(Executable, LAUNCH_PATH_CAPACITY, L"nyla-term-backend.exe") ||
        !BackendLogPath(Endpoint, LogPath, sizeof(LogPath)) || !WidePath(LogPath, LogWide, COUNT(LogWide)) || !Security)
        return false;

    SECURITY_ATTRIBUTES Inherited = Security->Attributes;
    Inherited.bInheritHandle = true;
    HANDLE Log = CreateFileW(LogWide, FILE_APPEND_DATA | READ_CONTROL | FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             &Inherited, OPEN_ALWAYS, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (Log == INVALID_HANDLE_VALUE)
        return false;

    HANDLE Null = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              &Inherited, OPEN_EXISTING, 0, nullptr);
    bool Ok = Null != INVALID_HANDLE_VALUE && PrivateFile(Log, false) &&
              SetHandleInformation((HANDLE)Lock, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    wchar_t* Line = PUSH_ALLOC(Scratch, wchar_t, 32768);
    wchar_t* Wide = PUSH_ALLOC(Scratch, wchar_t, 32768);
    uint32_t Size = 0;
    Ok = Ok && AppendArgument(Line, 32768, &Size, Executable);
    const char* Arguments[] = {Endpoint, Command ? Command : "--empty", "--startup-lock"};
    for (uint32_t i = 0; Ok && i < COUNT(Arguments); ++i)
        Ok = WidePath(Arguments[i], Wide, 32768) && AppendArgument(Line, 32768, &Size, Wide);

    swprintf(Wide, 32768, L"%llu", (unsigned long long)(uintptr_t)Lock);
    Ok = Ok && AppendArgument(Line, 32768, &Size, Wide);

    SIZE_T AttributeSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &AttributeSize);
    STARTUPINFOEXW Start{};
    Start.StartupInfo.cb = sizeof(Start);
    Start.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    Start.StartupInfo.hStdInput = Null;
    Start.StartupInfo.hStdOutput = Start.StartupInfo.hStdError = Log;
    Start.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)PushAlloc(Scratch, AttributeSize, 1, 16);
    bool Initialized = InitializeProcThreadAttributeList(Start.lpAttributeList, 1, 0, &AttributeSize) != 0;
    HANDLE Handles[] = {(HANDLE)Lock, Log, Null};
    Ok = Ok && Initialized && UpdateProcThreadAttribute(Start.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                                        Handles, sizeof(Handles), nullptr, nullptr);
    PROCESS_INFORMATION Process{};
    DWORD Flags = CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT;
    bool Started = Ok && CreateProcessW(Executable, Line, nullptr, nullptr, true, Flags | CREATE_BREAKAWAY_FROM_JOB,
                                        nullptr, nullptr, &Start.StartupInfo, &Process);
    Ok = Started || (Ok && CreateProcessW(Executable, Line, nullptr, nullptr, true, Flags, nullptr, nullptr,
                                          &Start.StartupInfo, &Process));
    if (Ok) {
        CloseHandle(Process.hThread);
        CloseHandle(Process.hProcess);
    }

    if (Initialized)
        DeleteProcThreadAttributeList(Start.lpAttributeList);

    SetHandleInformation((HANDLE)Lock, HANDLE_FLAG_INHERIT, 0);
    if (Null != INVALID_HANDLE_VALUE)
        CloseHandle(Null);

    CloseHandle(Log);

    return Ok;
}

static bool
LaunchBackend(alloc* Scratch, const char* Endpoint, const char* Command, intptr_t Lock)
{
    uint8_t* Mark = Scratch->At;
    bool Started = StartBackend(Scratch, Endpoint, Command, Lock);
    Scratch->At = Mark;

    return Started;
}
