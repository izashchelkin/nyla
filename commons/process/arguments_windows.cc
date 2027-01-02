#define COMMAND_LINE_CAPACITY 32768

static bool
AppendArgument(wchar_t* Line, uint32_t Capacity, uint32_t* Size, const wchar_t* Argument)
{
    if (*Size + 3 >= Capacity)
        return false;

    if (*Size)
        Line[(*Size)++] = L' ';

    Line[(*Size)++] = L'"';
    uint32_t Slashes = 0;
    for (const wchar_t* At = Argument;; ++At) {
        if (*At == L'\\') {
            ++Slashes;
            continue;
        }

        uint32_t Count = (*At == L'"' || !*At) ? Slashes * 2 : Slashes;
        if (*Size + Count + 3 >= Capacity)
            return false;

        while (Count--)
            Line[(*Size)++] = L'\\';

        Slashes = 0;
        if (!*At)
            break;

        if (*At == L'"')
            Line[(*Size)++] = L'\\';

        Line[(*Size)++] = *At;
    }

    Line[(*Size)++] = L'"';
    Line[*Size] = 0;

    return true;
}

static bool
CommandLine(wchar_t* Line, uint32_t Capacity, char** Argv)
{
    wchar_t Wide[COMMAND_LINE_CAPACITY];
    uint32_t Size = 0;
    for (; *Argv; ++Argv) {
        if (!WideText(*Argv, Wide, COMMAND_LINE_CAPACITY) || !AppendArgument(Line, Capacity, &Size, Wide))
            return false;
    }

    return true;
}
