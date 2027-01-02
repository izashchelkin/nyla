static bool
WideText(const char* Text, wchar_t* Wide, uint32_t Capacity)
{
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Text, -1, Wide, (int)Capacity) > 0;
}

static bool
FileMap(alloc* Scratch, const char* Path, uint8_t** Data, uint64_t* Size)
{
    uint8_t* Mark = Scratch->At;
    wchar_t* WidePath = PUSH_ALLOC_UNINITIALIZED(Scratch, wchar_t, SHARE_PATH_CAPACITY);
    HANDLE File = INVALID_HANDLE_VALUE;
    if (WideText(Path, WidePath, SHARE_PATH_CAPACITY))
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
    if (Capacity <= UINT32_MAX && WideText(Path, WidePath, SHARE_PATH_CAPACITY))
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
