static bool
FileMap(alloc* Scratch, const char* Path, uint8_t** Data, uint64_t* Size)
{
    uint8_t* Mark = Scratch->At;
    wchar_t* WidePath = PUSH_ALLOC_UNINITIALIZED(Scratch, wchar_t, SHARE_PATH_CAPACITY);
    HANDLE File = INVALID_HANDLE_VALUE;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Path, -1, WidePath, SHARE_PATH_CAPACITY))
        File = CreateFileW(WidePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);

    Scratch->At = Mark;
    if (File == INVALID_HANDLE_VALUE)
        return false;

    LARGE_INTEGER Length{};
    bool Sized = GetFileSizeEx(File, &Length) && Length.QuadPart > 0 && (uint64_t)Length.QuadPart <= SIZE_MAX;
    HANDLE Mapping = Sized ? CreateFileMappingW(File, nullptr, PAGE_READONLY, 0, 0, nullptr) : nullptr;
    CloseHandle(File);
    if (!Mapping)
        return false;

    *Size = (uint64_t)Length.QuadPart;
    *Data = (uint8_t*)MapViewOfFile(Mapping, FILE_MAP_READ, 0, 0, 0);
    CloseHandle(Mapping);

    return *Data != nullptr;
}

static bool
FileRead(alloc* Scratch, const char* Path, uint64_t Capacity, uint8_t** Data, uint64_t* Size)
{
    uint8_t* Buffer = PUSH_ALLOC_UNINITIALIZED(Scratch, uint8_t, Capacity);
    uint64_t Total = 0;

    uint8_t* Mark = Scratch->At;
    wchar_t* WidePath = PUSH_ALLOC_UNINITIALIZED(Scratch, wchar_t, SHARE_PATH_CAPACITY);
    HANDLE File = INVALID_HANDLE_VALUE;
    if (Capacity <= UINT32_MAX && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Path, -1, WidePath, SHARE_PATH_CAPACITY))
        File = CreateFileW(WidePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);

    Scratch->At = Mark;
    if (File == INVALID_HANDLE_VALUE)
        return false;

    DWORD Count = 0;
    while (Total < Capacity && ReadFile(File, Buffer + Total, (DWORD)(Capacity - Total), &Count, nullptr) && Count)
        Total += Count;

    CloseHandle(File);

    *Data = Buffer;
    *Size = Total;

    return Total > 0;
}

static void
FileUnmap(uint8_t* Data, uint64_t Size)
{
    UnmapViewOfFile(Data);
}

static char*
ShareExecutableBase(alloc* Scratch, char* Path)
{
    wchar_t* WidePath = PUSH_ALLOC_UNINITIALIZED(Scratch, wchar_t, SHARE_PATH_CAPACITY);
    DWORD Length = GetModuleFileNameW(nullptr, WidePath, SHARE_PATH_CAPACITY);
    if (!Length || Length >= SHARE_PATH_CAPACITY ||
        !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, WidePath, -1, Path, SHARE_PATH_CAPACITY, nullptr, nullptr))
        return nullptr;

    return strrchr(Path, '\\');
}

static share_root*
ShareSystemRoots(alloc* Scratch)
{
    share_root*  Head = nullptr;
    share_root** Tail = &Head;
    wchar_t* WidePath = PUSH_ALLOC_UNINITIALIZED(Scratch, wchar_t, SHARE_PATH_CAPACITY);
    char* Root = PUSH_ALLOC_UNINITIALIZED(Scratch, char, SHARE_PATH_CAPACITY);

    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, WidePath)) &&
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, WidePath, -1, Root, SHARE_PATH_CAPACITY, nullptr, nullptr)) {
        size_t Offset = strlen(Root);
        int Size = snprintf(Root + Offset, SHARE_PATH_CAPACITY - Offset, "/");
        if (Size > 0 && (size_t)Size < SHARE_PATH_CAPACITY - Offset)
            AddShareRoot(Scratch, &Tail, Root);
    }

    UINT WindowsLength = GetWindowsDirectoryW(WidePath, SHARE_PATH_CAPACITY);
    if (WindowsLength < 3 || WindowsLength >= SHARE_PATH_CAPACITY)
        return Head;

    wcscpy(WidePath + 3, L"pkg\\*");
    WIN32_FIND_DATAW Entry;
    HANDLE Find = FindFirstFileW(WidePath, &Entry);
    if (Find == INVALID_HANDLE_VALUE)
        return Head;

    char* Package = PUSH_ALLOC_UNINITIALIZED(Scratch, char, SHARE_PATH_CAPACITY);
    do {
        if (!(Entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || Entry.cFileName[0] == L'.' ||
            !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, Entry.cFileName, -1, Package, SHARE_PATH_CAPACITY,
                                 nullptr, nullptr))
            continue;

        int Size = snprintf(Root, SHARE_PATH_CAPACITY, "%c:/pkg/%s/share/", (char)WidePath[0], Package);
        if (Size > 0 && (size_t)Size < SHARE_PATH_CAPACITY)
            AddShareRoot(Scratch, &Tail, Root);
    } while (FindNextFileW(Find, &Entry));

    FindClose(Find);

    return Head;
}
