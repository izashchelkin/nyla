static void
StdioBinary(FILE* File)
{
    _setmode(_fileno(File), _O_BINARY);
}

static void
StdioAttachConsole()
{
    HANDLE Output = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE Error = GetStdHandle(STD_ERROR_HANDLE);
    bool HasOutput = Output && Output != INVALID_HANDLE_VALUE && GetFileType(Output) != FILE_TYPE_UNKNOWN;
    bool HasError = Error && Error != INVALID_HANDLE_VALUE && GetFileType(Error) != FILE_TYPE_UNKNOWN;
    if ((HasOutput && HasError) || !AttachConsole(ATTACH_PARENT_PROCESS))
        return;

    FILE* File = nullptr;
    if (HasOutput)
        SetStdHandle(STD_OUTPUT_HANDLE, Output);
    else
        freopen_s(&File, "CONOUT$", "w", stdout);

    if (HasError)
        SetStdHandle(STD_ERROR_HANDLE, Error);
    else
        freopen_s(&File, "CONOUT$", "w", stderr);
}
