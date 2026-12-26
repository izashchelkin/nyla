static bool
SaveWidePath(const char* Path, wchar_t* Wide)
{
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Path, -1, Wide, SAVE_PATH_CAPACITY) != 0;
}

static void
SaveMakeDirectory(const char* Path)
{
    wchar_t Wide[SAVE_PATH_CAPACITY];
    if (SaveWidePath(Path, Wide))
        CreateDirectoryW(Wide, nullptr);
}

static bool
SaveFileRead(const char* Path, void* Data, uint64_t Size)
{
    uint64_t Total = 0;

    wchar_t Wide[SAVE_PATH_CAPACITY];
    if (!SaveWidePath(Path, Wide))
        return false;

    HANDLE File = CreateFileW(Wide, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (File == INVALID_HANDLE_VALUE)
        return false;

    LARGE_INTEGER Length{};
    bool Valid = GetFileSizeEx(File, &Length) && (uint64_t)Length.QuadPart == Size;
    DWORD Count = 0;
    while (Valid && Total < Size &&
           ReadFile(File, (uint8_t*)Data + Total, (DWORD)(Size - Total < SAVE_IO_CHUNK ? Size - Total : SAVE_IO_CHUNK), &Count, nullptr) && Count)
        Total += Count;

    CloseHandle(File);

    return Valid && Total == Size;
}

static bool
SaveFileWrite(const char* Temp, const char* Path, void* Data, uint64_t Size)
{
    uint64_t Total = 0;

    wchar_t WideTemp[SAVE_PATH_CAPACITY];
    wchar_t WidePath[SAVE_PATH_CAPACITY];
    if (!SaveWidePath(Temp, WideTemp) || !SaveWidePath(Path, WidePath))
        return false;

    HANDLE File = CreateFileW(WideTemp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (File == INVALID_HANDLE_VALUE)
        return false;

    DWORD Count = 0;
    while (Total < Size &&
           WriteFile(File, (uint8_t*)Data + Total, (DWORD)(Size - Total < SAVE_IO_CHUNK ? Size - Total : SAVE_IO_CHUNK), &Count, nullptr) && Count)
        Total += Count;

    bool Written = Total == Size && FlushFileBuffers(File);
    CloseHandle(File);
    if (Written && MoveFileExW(WideTemp, WidePath, MOVEFILE_REPLACE_EXISTING))
        return true;

    DeleteFileW(WideTemp);

    return false;
}

static void
SaveFileDelete(const char* Path)
{
    wchar_t Wide[SAVE_PATH_CAPACITY];
    if (SaveWidePath(Path, Wide))
        DeleteFileW(Wide);
}
