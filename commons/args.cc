struct std_args
{
    int    Count;
    char** Values;
};

static std_args StdArgs{};

static std_args
ParseStdArgs()
{
#if defined(_WIN32)
    if (!StdArgs.Values) {
        DASSERT(Mems);

        std_args Parsed{};
        wchar_t** WideArgs = CommandLineToArgvW(GetCommandLineW(), &Parsed.Count);
        if (!WideArgs)
            return std_args{};

        Parsed.Values = PUSH_ALLOC(&PermanentAlloc, char*, Parsed.Count + 1);

        for (int i = 0; i < Parsed.Count; ++i) {
            int Size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, WideArgs[i], -1, nullptr, 0, nullptr, nullptr);
            if (Size <= 0) {
                LocalFree(WideArgs);

                return std_args{};
            }

            Parsed.Values[i] = PUSH_ALLOC(&PermanentAlloc, char, Size);
            if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, WideArgs[i], -1, Parsed.Values[i], Size, nullptr, nullptr) != Size) {
                LocalFree(WideArgs);

                return std_args{};
            }
        }

        Parsed.Values[Parsed.Count] = nullptr;
        LocalFree(WideArgs);
        StdArgs = Parsed;
    }
#endif

    return StdArgs;
}
