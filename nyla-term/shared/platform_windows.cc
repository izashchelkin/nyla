struct private_security
{
    SECURITY_DESCRIPTOR Descriptor;
    SECURITY_ATTRIBUTES Attributes;
    alignas(TOKEN_USER) uint8_t User[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
    alignas(ACL) uint8_t Acl[sizeof(ACL) + sizeof(ACCESS_ALLOWED_ACE) + SECURITY_MAX_SID_SIZE];
};

static private_security PrivateSecurityData;
static bool PrivateSecurityReady;
static uint32_t PipeSerial;

struct pipe_io
{
    OVERLAPPED Op;
    uint8_t    Bytes[4096];
    bool       Pending;
};

static void
WindowsError(DWORD Error)
{
    switch (Error) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND: {
        errno = ENOENT;
    } break;

    case ERROR_PIPE_BUSY:
    case ERROR_SHARING_VIOLATION:
    case ERROR_LOCK_VIOLATION: {
        errno = EAGAIN;
    } break;

    case ERROR_ACCESS_DENIED: {
        errno = EACCES;
    } break;

    default: {
        errno = EIO;
    } break;
    }
}

static bool
WidePath(const char* Text, wchar_t* Wide, uint32_t Capacity)
{
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Text, -1, Wide, Capacity) > 0;
}

static bool
InitPrivateSecurity(private_security* Security)
{
    HANDLE Token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &Token))
        return false;

    DWORD Size = 0;
    bool Ok = GetTokenInformation(Token, TokenUser, Security->User, sizeof(Security->User), &Size) != 0;
    CloseHandle(Token);
    if (!Ok)
        return false;

    PSID Sid = ((TOKEN_USER*)Security->User)->User.Sid;
    ACL* Acl = (ACL*)Security->Acl;
    if (!InitializeAcl(Acl, sizeof(Security->Acl), ACL_REVISION) ||
        !AddAccessAllowedAceEx(Acl, ACL_REVISION, OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE, GENERIC_ALL, Sid) ||
        !InitializeSecurityDescriptor(&Security->Descriptor, SECURITY_DESCRIPTOR_REVISION) ||
        !SetSecurityDescriptorOwner(&Security->Descriptor, Sid, false) ||
        !SetSecurityDescriptorDacl(&Security->Descriptor, true, Acl, false) ||
        !SetSecurityDescriptorControl(&Security->Descriptor, SE_DACL_PROTECTED, SE_DACL_PROTECTED))
        return false;

    Security->Attributes.nLength = sizeof(Security->Attributes);
    Security->Attributes.lpSecurityDescriptor = &Security->Descriptor;

    return true;
}

static private_security*
PrivateSecurity()
{
    if (!PrivateSecurityReady)
        PrivateSecurityReady = InitPrivateSecurity(&PrivateSecurityData);

    return PrivateSecurityReady ? &PrivateSecurityData : nullptr;
}

static PSID
PrivateSid(private_security* Security)
{
    return ((TOKEN_USER*)Security->User)->User.Sid;
}

static bool
SiblingPath(wchar_t* Path, uint32_t Capacity, const wchar_t* Name)
{
    DWORD Length = GetModuleFileNameW(nullptr, Path, Capacity);
    wchar_t* Base = (Length && Length < Capacity) ? wcsrchr(Path, '\\') : nullptr;
    if (!Base || (uint32_t)(Base + 1 - Path) + wcslen(Name) >= Capacity)
        return false;

    wcscpy(Base + 1, Name);

    return true;
}

static uint64_t
PathHash(uint8_t* Bytes, uint32_t Size)
{
    uint64_t Hash = 14695981039346656037ull;
    for (uint32_t i = 0; i < Size; ++i) {
        Hash ^= Bytes[i];
        Hash *= 1099511628211ull;
    }

    return Hash;
}

static bool
PipePrefix(char* Prefix, uint32_t Capacity)
{
    private_security* Security = PrivateSecurity();
    if (!Security)
        return false;

    PSID Sid = PrivateSid(Security);
    uint64_t Hash = PathHash((uint8_t*)Sid, GetLengthSid(Sid));
    int Size = snprintf(Prefix, Capacity, "\\\\.\\pipe\\nyla-term-%016llx", (unsigned long long)Hash);

    return Size > 0 && (uint32_t)Size < Capacity;
}

static bool
UserDirectory(char* Directory, uint32_t Capacity)
{
    wchar_t Wide[MAX_PATH];
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, Wide)))
        return false;

    int Length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, Wide, -1, Directory, (int)Capacity, nullptr, nullptr);
    if (Length <= 0)
        return false;

    uint32_t At = (uint32_t)Length - 1;
    int Size = snprintf(Directory + At, Capacity - At, "\\nyla-term");

    return Size > 0 && (uint32_t)Size < Capacity - At;
}

static uint32_t
ReadSettingFile(const char* Directory, const char* Name, char* Value, uint32_t Capacity)
{
    char Bytes[512];
    wchar_t Path[512];
    int Size = snprintf(Bytes, sizeof(Bytes), "%s\\%s", Directory, Name);
    if (Size <= 0 || (uint32_t)Size >= sizeof(Bytes) || !WidePath(Bytes, Path, COUNT(Path)))
        return 0;

    HANDLE File = CreateFileW(Path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (File == INVALID_HANDLE_VALUE)
        return 0;

    DWORD Read = 0;
    bool Ok = ReadFile(File, Value, Capacity, &Read, nullptr);
    CloseHandle(File);

    return Ok && Read < Capacity ? Read : 0;
}

static bool
PrivateFile(HANDLE File, bool Directory)
{
    BY_HANDLE_FILE_INFORMATION Info{};
    if (!GetFileInformationByHandle(File, &Info) || (Info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        ((Info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) != Directory)
        return false;

    private_security* Security = PrivateSecurity();
    if (!Security)
        return false;

    PSID Owner = nullptr;
    ACL* Acl = nullptr;
    PSECURITY_DESCRIPTOR Descriptor = nullptr;
    if (GetSecurityInfo(File, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                        &Owner, nullptr, &Acl, nullptr, &Descriptor) != ERROR_SUCCESS)
        return false;

    PSID Sid = PrivateSid(Security);
    bool Ok = Owner && EqualSid(Owner, Sid) && Acl;
    for (uint32_t i = 0; Ok && i < Acl->AceCount; ++i) {
        ACE_HEADER* Header = nullptr;
        Ok = GetAce(Acl, i, (void**)&Header) != 0;
        if (!Ok)
            break;

        if (Header->AceType == ACCESS_ALLOWED_ACE_TYPE)
            Ok = EqualSid(&((ACCESS_ALLOWED_ACE*)Header)->SidStart, Sid) != 0;
        else if (Header->AceType != ACCESS_DENIED_ACE_TYPE)
            Ok = false;
    }

    LocalFree(Descriptor);

    return Ok;
}

static bool
PrivateDirectory(const char* Path)
{
    wchar_t Wide[4096];
    private_security* Security = PrivateSecurity();
    if (!WidePath(Path, Wide, COUNT(Wide)) || !Security)
        return false;

    if (!CreateDirectoryW(Wide, &Security->Attributes) && GetLastError() != ERROR_ALREADY_EXISTS)
        return false;

    HANDLE File = CreateFileW(Wide, READ_CONTROL | FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (File == INVALID_HANDLE_VALUE)
        return false;

    bool Ok = PrivateFile(File, true);
    CloseHandle(File);

    return Ok;
}

static int32_t
PipeTransfer(HANDLE Pipe, pipe_io* Io, uint8_t* Bytes, uint32_t Size, bool Writing)
{
    DWORD Count = 0;
    if (Io->Pending) {
        if (!GetOverlappedResult(Pipe, &Io->Op, &Count, false)) {
            if (GetLastError() == ERROR_IO_INCOMPLETE)
                return 0;

            Io->Pending = false;

            return -1;
        }

        Io->Pending = false;
    } else {
        if (!Io->Op.hEvent)
            Io->Op.hEvent = CreateEventW(nullptr, true, false, nullptr);

        if (!Io->Op.hEvent)
            return -1;

        ResetEvent(Io->Op.hEvent);
        uint32_t Capacity = MinU32(Size, (uint32_t)sizeof(Io->Bytes));
        if (Writing)
            memcpy(Io->Bytes, Bytes, Capacity);

        bool Complete = Writing ? WriteFile(Pipe, Io->Bytes, Capacity, &Count, &Io->Op) != 0 :
                                  ReadFile(Pipe, Io->Bytes, Capacity, &Count, &Io->Op) != 0;
        if (!Complete) {
            if (GetLastError() != ERROR_IO_PENDING)
                return -1;

            Io->Pending = true;

            return 0;
        }
    }

    if (!Count || Count > Size)
        return -1;

    if (!Writing)
        memcpy(Bytes, Io->Bytes, Count);

    return (int32_t)Count;
}

static void
ClosePipeIo(HANDLE Pipe, pipe_io* Io)
{
    if (Io->Pending) {
        CancelIoEx(Pipe, &Io->Op);
        DWORD Count = 0;
        GetOverlappedResult(Pipe, &Io->Op, &Count, true);
    }

    if (Io->Op.hEvent)
        CloseHandle(Io->Op.hEvent);

    *Io = pipe_io{};
}

static bool
PipePair(HANDLE* Parent, HANDLE* Child, bool Writing)
{
    wchar_t Name[128];
    swprintf(Name, COUNT(Name), L"\\\\.\\pipe\\nyla-term-pty-%lu-%llu-%u", GetCurrentProcessId(),
             (unsigned long long)GetTickCount64(), ++PipeSerial);
    private_security* Security = PrivateSecurity();
    if (!Security)
        return false;

    *Parent = CreateNamedPipeW(Name, (Writing ? PIPE_ACCESS_OUTBOUND : PIPE_ACCESS_INBOUND) |
                               FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                               PIPE_TYPE_BYTE | PIPE_REJECT_REMOTE_CLIENTS, 1, 65536, 65536, 0, &Security->Attributes);
    if (*Parent == INVALID_HANDLE_VALUE)
        return false;

    OVERLAPPED Connect{};
    Connect.hEvent = CreateEventW(nullptr, true, false, nullptr);
    if (!Connect.hEvent) {
        CloseHandle(*Parent);
        *Parent = *Child = INVALID_HANDLE_VALUE;

        return false;
    }

    bool Ok = ConnectNamedPipe(*Parent, &Connect) || GetLastError() == ERROR_IO_PENDING;
    *Child = Ok ? CreateFileW(Name, Writing ? GENERIC_READ : GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr) : INVALID_HANDLE_VALUE;
    DWORD Count = 0;
    Ok = Ok && *Child != INVALID_HANDLE_VALUE && GetOverlappedResult(*Parent, &Connect, &Count, true);
    if (!Ok) {
        CancelIoEx(*Parent, &Connect);
        GetOverlappedResult(*Parent, &Connect, &Count, true);
        if (*Child != INVALID_HANDLE_VALUE)
            CloseHandle(*Child);

        CloseHandle(*Parent);
        *Parent = *Child = INVALID_HANDLE_VALUE;
    }

    CloseHandle(Connect.hEvent);

    return Ok;
}

static bool
AppendArgument(wchar_t* Text, uint32_t Capacity, uint32_t* Size, wchar_t* Argument)
{
    if (*Size + 3 >= Capacity)
        return false;

    if (*Size)
        Text[(*Size)++] = ' ';

    Text[(*Size)++] = '"';
    uint32_t Slashes = 0;
    for (wchar_t* At = Argument;; ++At) {
        if (*At == '\\') {
            ++Slashes;
            continue;
        }

        uint32_t Count = (*At == '"' || !*At) ? Slashes * 2 : Slashes;
        if (*Size + Count + 3 >= Capacity)
            return false;

        while (Count--)
            Text[(*Size)++] = '\\';

        Slashes = 0;
        if (!*At)
            break;

        if (*At == '"')
            Text[(*Size)++] = '\\';

        Text[(*Size)++] = *At;
    }

    Text[(*Size)++] = '"';
    Text[*Size] = 0;

    return true;
}
