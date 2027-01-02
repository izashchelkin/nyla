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
