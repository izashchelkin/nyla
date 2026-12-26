typedef HANDLE asset_file;

static bool
AssetFileOpen(const char* Path, HANDLE* File, uint64_t* Size)
{
    wchar_t Wide[ASSET_PATH_CAPACITY];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Path, -1, Wide, ASSET_PATH_CAPACITY))
        return false;

    *File = CreateFileW(Wide, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (*File == INVALID_HANDLE_VALUE)
        return false;

    LARGE_INTEGER FileSize{};
    *Size = GetFileSizeEx(*File, &FileSize) ? (uint64_t)FileSize.QuadPart : 0;

    return true;
}

static uint64_t
AssetFileRead(HANDLE File, uint8_t* Data, uint64_t Size)
{
    uint64_t Total = 0;
    DWORD Count = 0;
    while (Total < Size &&
           ReadFile(File, Data + Total, (DWORD)(Size - Total < ASSET_IO_CHUNK ? Size - Total : ASSET_IO_CHUNK), &Count, nullptr) && Count)
        Total += Count;

    return Total;
}

static void
AssetFileClose(HANDLE File)
{
    CloseHandle(File);
}
