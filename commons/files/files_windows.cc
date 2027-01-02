struct dir_scan
{
    HANDLE           Find;
    WIN32_FIND_DATAW Data;
    bool             First;
};

static bool
PathKind(const char* Path, uint32_t* Kind)
{
    *Kind = PATH_MISSING;
    wchar_t Wide[FILE_PATH_CAPACITY];
    if (!WideText(Path, Wide, FILE_PATH_CAPACITY))
        return false;

    DWORD Attributes = GetFileAttributesW(Wide);
    if (Attributes == INVALID_FILE_ATTRIBUTES) {
        DWORD Code = GetLastError();
        return Code == ERROR_FILE_NOT_FOUND || Code == ERROR_PATH_NOT_FOUND || Code == ERROR_INVALID_NAME;
    }

    if (Attributes & FILE_ATTRIBUTE_REPARSE_POINT)
        *Kind = PATH_LINK;
    else
        *Kind = Attributes & FILE_ATTRIBUTE_DIRECTORY ? PATH_DIRECTORY : PATH_FILE;

    return true;
}

static bool
FileExists(const char* Path)
{
    wchar_t Wide[FILE_PATH_CAPACITY];

    return WideText(Path, Wide, FILE_PATH_CAPACITY) && GetFileAttributesW(Wide) != INVALID_FILE_ATTRIBUTES;
}

static bool
MakeDirs(char* Path)
{
    wchar_t Wide[FILE_PATH_CAPACITY];
    if (!WideText(Path, Wide, FILE_PATH_CAPACITY))
        return false;

    for (wchar_t* At = Wide + 1; *At; ++At) {
        if (*At != L'/' && *At != L'\\')
            continue;

        wchar_t Separator = *At;
        *At = 0;
        CreateDirectoryW(Wide, nullptr);
        *At = Separator;
    }

    CreateDirectoryW(Wide, nullptr);
    DWORD Attributes = GetFileAttributesW(Wide);

    return Attributes != INVALID_FILE_ATTRIBUTES && (Attributes & FILE_ATTRIBUTE_DIRECTORY);
}

static bool
MovePath(const char* From, const char* To, DWORD Flags)
{
    wchar_t WideFrom[FILE_PATH_CAPACITY];
    wchar_t WideTo[FILE_PATH_CAPACITY];

    return WideText(From, WideFrom, FILE_PATH_CAPACITY) && WideText(To, WideTo, FILE_PATH_CAPACITY) && MoveFileExW(WideFrom, WideTo, Flags);
}

static bool
MoveOver(const char* From, const char* To)
{
    return MovePath(From, To, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

static bool
MoveNew(const char* From, const char* To)
{
    return MovePath(From, To, 0);
}

static bool
DirOpen(dir_scan* Scan, const char* Path, bool* Missing)
{
    *Missing = false;
    Scan->First = true;
    wchar_t Pattern[FILE_PATH_CAPACITY];
    if (!WideText(Path, Pattern, FILE_PATH_CAPACITY - 2))
        return false;

    size_t Length = wcslen(Pattern);
    if (Length && Pattern[Length - 1] != L'/' && Pattern[Length - 1] != L'\\')
        Pattern[Length++] = L'/';

    Pattern[Length++] = L'*';
    Pattern[Length] = 0;

    Scan->Find = FindFirstFileW(Pattern, &Scan->Data);
    if (Scan->Find != INVALID_HANDLE_VALUE)
        return true;

    DWORD Code = GetLastError();
    *Missing = Code == ERROR_PATH_NOT_FOUND;

    return Code == ERROR_FILE_NOT_FOUND;
}

static bool
DirNext(dir_scan* Scan, char* Name, uint64_t Capacity, bool* Done)
{
    while (true) {
        if (Scan->Find == INVALID_HANDLE_VALUE) {
            *Done = true;
            return true;
        }

        if (!Scan->First && !FindNextFileW(Scan->Find, &Scan->Data)) {
            *Done = GetLastError() == ERROR_NO_MORE_FILES;
            return *Done;
        }

        Scan->First = false;
        if (!wcscmp(Scan->Data.cFileName, L".") || !wcscmp(Scan->Data.cFileName, L".."))
            continue;

        return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, Scan->Data.cFileName, -1, Name, (int)Capacity, nullptr, nullptr) != 0;
    }
}

static void
DirClose(dir_scan* Scan)
{
    if (Scan->Find != INVALID_HANDLE_VALUE)
        FindClose(Scan->Find);
}

static bool
SaveFileRead(const char* Path, void* Data, uint64_t Size)
{
    uint64_t Total = 0;

    wchar_t Wide[FILE_PATH_CAPACITY];
    if (!WideText(Path, Wide, FILE_PATH_CAPACITY))
        return false;

    HANDLE File = CreateFileW(Wide, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (File == INVALID_HANDLE_VALUE)
        return false;

    LARGE_INTEGER Length{};
    bool Valid = GetFileSizeEx(File, &Length) && (uint64_t)Length.QuadPart == Size;
    DWORD Count = 0;
    while (Valid && Total < Size &&
           ReadFile(File, (uint8_t*)Data + Total, (DWORD)(Size - Total < FILE_IO_CHUNK ? Size - Total : FILE_IO_CHUNK), &Count, nullptr) && Count)
        Total += Count;

    CloseHandle(File);

    return Valid && Total == Size;
}

static bool
SaveFileWrite(const char* Temp, const char* Path, void* Data, uint64_t Size)
{
    uint64_t Total = 0;

    wchar_t WideTemp[FILE_PATH_CAPACITY];
    wchar_t WidePath[FILE_PATH_CAPACITY];
    if (!WideText(Temp, WideTemp, FILE_PATH_CAPACITY) || !WideText(Path, WidePath, FILE_PATH_CAPACITY))
        return false;

    HANDLE File = CreateFileW(WideTemp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (File == INVALID_HANDLE_VALUE)
        return false;

    DWORD Count = 0;
    while (Total < Size &&
           WriteFile(File, (uint8_t*)Data + Total, (DWORD)(Size - Total < FILE_IO_CHUNK ? Size - Total : FILE_IO_CHUNK), &Count, nullptr) && Count)
        Total += Count;

    bool Written = Total == Size && FlushFileBuffers(File);
    CloseHandle(File);
    if (Written && MoveFileExW(WideTemp, WidePath, MOVEFILE_REPLACE_EXISTING))
        return true;

    DeleteFileW(WideTemp);

    return false;
}

static bool
FileDelete(const char* Path)
{
    wchar_t Wide[FILE_PATH_CAPACITY];
    if (!WideText(Path, Wide, FILE_PATH_CAPACITY))
        return false;

    if (DeleteFileW(Wide))
        return true;

    DWORD Code = GetLastError();

    return Code == ERROR_FILE_NOT_FOUND || Code == ERROR_PATH_NOT_FOUND;
}
