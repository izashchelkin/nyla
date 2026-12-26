static bool
SaveBaseDirectory(char* Path)
{
    wchar_t Wide[MAX_PATH];
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, Wide)))
        return false;

    int Size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, Wide, -1, Path, SAVE_PATH_CAPACITY, nullptr, nullptr) - 1;

    return Size > 0 && Size < SAVE_PATH_CAPACITY;
}
