static uint64_t
MetricsWallNanos()
{
    FILETIME Now{};
    GetSystemTimePreciseAsFileTime(&Now);
    uint64_t Ticks = (uint64_t)Now.dwHighDateTime << 32 | Now.dwLowDateTime;

    return (Ticks - 116444736000000000ull) * 100;
}

static bool
MetricsStateDirectory(char* Path, uint32_t Capacity)
{
    wchar_t Wide[METRICS_PATH_CAPACITY];
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, Wide)))
        return false;

    char Base[METRICS_PATH_CAPACITY];
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, Wide, -1, Base, sizeof(Base), nullptr, nullptr))
        return false;

    int Size = snprintf(Path, Capacity, "%s/nyla-metrics", Base);
    if (Size <= 0 || (uint32_t)Size >= Capacity || !WideText(Path, Wide, COUNT(Wide)))
        return false;

    CreateDirectoryW(Wide, nullptr);
    DWORD Attributes = GetFileAttributesW(Wide);

    return Attributes != INVALID_FILE_ATTRIBUTES && (Attributes & FILE_ATTRIBUTE_DIRECTORY);
}

static metrics_file
MetricsFileMap(const char* Path, bool Write, uint8_t** Data, uint64_t* Size, uint64_t* Id)
{
    wchar_t Wide[METRICS_PATH_CAPACITY];
    if (!WideText(Path, Wide, COUNT(Wide)))
        return MetricsFile_Failed;

    DWORD Access = Write ? GENERIC_READ | GENERIC_WRITE : GENERIC_READ;
    HANDLE File = CreateFileW(Wide, Access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (File == INVALID_HANDLE_VALUE)
        return GetLastError() == ERROR_FILE_NOT_FOUND ? MetricsFile_Missing : MetricsFile_Failed;

    BY_HANDLE_FILE_INFORMATION Info{};
    bool Known = GetFileInformationByHandle(File, &Info);
    uint64_t Bytes = (uint64_t)Info.nFileSizeHigh << 32 | Info.nFileSizeLow;
    HANDLE Mapping = Known && Bytes ? CreateFileMappingW(File, nullptr, Write ? PAGE_READWRITE : PAGE_READONLY, 0, 0, nullptr)
                                    : nullptr;
    CloseHandle(File);

    void* Mapped = Mapping ? MapViewOfFile(Mapping, Write ? FILE_MAP_READ | FILE_MAP_WRITE : FILE_MAP_READ, 0, 0, 0) : nullptr;
    if (Mapping)
        CloseHandle(Mapping);

    if (Known && !Bytes)
        return MetricsFile_Invalid;

    if (!Mapped)
        return MetricsFile_Failed;

    *Data = (uint8_t*)Mapped;
    *Size = Bytes;
    *Id = (uint64_t)Info.nFileIndexHigh << 32 | Info.nFileIndexLow;

    return MetricsFile_Mapped;
}

static void
MetricsFileUnmap(void* Data, uint64_t Size)
{
    UnmapViewOfFile(Data);
}

static bool
MetricsFileId(const char* Path, uint64_t* Id)
{
    wchar_t Wide[METRICS_PATH_CAPACITY];
    if (!WideText(Path, Wide, COUNT(Wide)))
        return false;

    HANDLE File = CreateFileW(Wide, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (File == INVALID_HANDLE_VALUE)
        return false;

    BY_HANDLE_FILE_INFORMATION Info{};
    bool Known = GetFileInformationByHandle(File, &Info);
    CloseHandle(File);
    *Id = (uint64_t)Info.nFileIndexHigh << 32 | Info.nFileIndexLow;

    return Known;
}

static bool
MetricsFileCreate(const char* Path, uint64_t Size, void* Data, uint32_t DataSize)
{
    char Temp[METRICS_PATH_CAPACITY];
    snprintf(Temp, sizeof(Temp), "%s.%u", Path, (unsigned)GetCurrentProcessId());

    wchar_t Wide[METRICS_PATH_CAPACITY];
    wchar_t WideTemp[METRICS_PATH_CAPACITY];
    if (!WideText(Path, Wide, COUNT(Wide)) || !WideText(Temp, WideTemp, COUNT(WideTemp)))
        return false;

    HANDLE File = CreateFileW(WideTemp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (File == INVALID_HANDLE_VALUE)
        return false;

    DWORD Returned = 0;
    DeviceIoControl(File, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &Returned, nullptr);

    LARGE_INTEGER End{};
    End.QuadPart = (LONGLONG)Size;
    LARGE_INTEGER Start{};
    DWORD Written = 0;
    bool Ok = SetFilePointerEx(File, End, nullptr, FILE_BEGIN) && SetEndOfFile(File) &&
              SetFilePointerEx(File, Start, nullptr, FILE_BEGIN) && WriteFile(File, Data, DataSize, &Written, nullptr) &&
              Written == DataSize;
    CloseHandle(File);

    if (!Ok || !MoveFileExW(WideTemp, Wide, MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(WideTemp);
        return false;
    }

    return true;
}

static uint32_t
MetricsListRings(const char* Directory, char (*Names)[METRICS_APP_CAPACITY], uint32_t Capacity)
{
    char Pattern[METRICS_PATH_CAPACITY];
    snprintf(Pattern, sizeof(Pattern), "%s/*" METRICS_RING_SUFFIX, Directory);

    wchar_t Wide[METRICS_PATH_CAPACITY];
    if (!WideText(Pattern, Wide, COUNT(Wide)))
        return 0;

    WIN32_FIND_DATAW Entry{};
    HANDLE Find = FindFirstFileW(Wide, &Entry);
    if (Find == INVALID_HANDLE_VALUE)
        return 0;

    uint32_t Count = 0;
    do {
        char File[METRICS_PATH_CAPACITY];
        bool Converted = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, Entry.cFileName, -1, File, sizeof(File),
                                             nullptr, nullptr) != 0;
        if (Converted && !(Entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && MetricsRingName(File, Names[Count]))
            ++Count;
    } while (Count < Capacity && FindNextFileW(Find, &Entry));

    FindClose(Find);

    return Count;
}
