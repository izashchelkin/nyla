typedef HRESULT(WINAPI* conpty_create)(COORD, HANDLE, HANDLE, DWORD, HPCON*);
typedef HRESULT(WINAPI* conpty_resize)(HPCON, COORD);
typedef void(WINAPI* conpty_close)(HPCON);
typedef HRESULT(WINAPI* conpty_release)(HPCON);

struct conpty_api
{
    conpty_create  Create;
    conpty_resize  Resize;
    conpty_close   Close;
    conpty_release Release;
};

static conpty_api Conpty;

static bool
LoadConpty(alloc* Scratch)
{
    if (Conpty.Create)
        return true;

    uint8_t* Mark = Scratch->At;
    wchar_t* Path = PUSH_ALLOC_UNINITIALIZED(Scratch, wchar_t, PTY_COMMAND_CAPACITY);
    HMODULE Module = nullptr;
    if (SiblingPath(Path, PTY_COMMAND_CAPACITY, L"conpty.dll"))
        Module = LoadLibraryExW(Path, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);

    Scratch->At = Mark;
    if (!Module)
        return false;

    conpty_api Loaded{(conpty_create)(void*)GetProcAddress(Module, "ConptyCreatePseudoConsole"),
                      (conpty_resize)(void*)GetProcAddress(Module, "ConptyResizePseudoConsole"),
                      (conpty_close)(void*)GetProcAddress(Module, "ConptyClosePseudoConsole"),
                      (conpty_release)(void*)GetProcAddress(Module, "ConptyReleasePseudoConsole")};
    if (!Loaded.Create || !Loaded.Resize || !Loaded.Close || !Loaded.Release) {
        FreeLibrary(Module);
        SetLastError(ERROR_PROC_NOT_FOUND);

        return false;
    }

    Conpty = Loaded;

    return true;
}

static void
InitPty(pty* Pty)
{
    *Pty = pty{};
    Pty->Input = Pty->Output = INVALID_HANDLE_VALUE;
}

static void
PtyClose(pty* Pty)
{
    if (Pty->Job)
        TerminateJobObject(Pty->Job, 0);

    if (Pty->Input != INVALID_HANDLE_VALUE) {
        CloseBackendIo(&Pty->Work, Pty->Input, &Pty->Write.Io);
        CloseHandle(Pty->Input);
        Pty->Input = INVALID_HANDLE_VALUE;
    }

    if (Pty->Output != INVALID_HANDLE_VALUE) {
        CloseBackendIo(&Pty->Work, Pty->Output, &Pty->Read.Io);
        CloseHandle(Pty->Output);
        Pty->Output = INVALID_HANDLE_VALUE;
    }

    if (Pty->Console) {
        Conpty.Close(Pty->Console);
        Pty->Console = nullptr;
    }

    if (Pty->Process) {
        CloseHandle(Pty->Process);
        Pty->Process = nullptr;
    }

    if (Pty->Job) {
        CloseHandle(Pty->Job);
        Pty->Job = nullptr;
    }

    RemoveBackendWork(&Pty->Work);
    Pty->Eof = true;
    Pty->Begin = Pty->End = 0;
}

static bool
BuildChildEnvironment(wchar_t* Block, uint32_t Capacity)
{
    wchar_t* Inherited = GetEnvironmentStringsW();
    if (!Inherited)
        return false;

    uint32_t Size = 0;
    bool Ok = true;
    for (wchar_t* At = Inherited; *At && Ok; At += wcslen(At) + 1) {
        uint32_t Length = (uint32_t)wcslen(At) + 1;
        if (!_wcsnicmp(At, L"TERM=", 5) || !_wcsnicmp(At, L"COLORTERM=", 10))
            continue;

        Ok = Size + Length < Capacity;
        if (Ok) {
            memcpy(Block + Size, At, Length * sizeof(wchar_t));
            Size += Length;
        }
    }

    FreeEnvironmentStringsW(Inherited);

    wchar_t Extra[] = L"COLORTERM=truecolor\0";
    Ok = Ok && Size + COUNT(Extra) <= Capacity;
    if (Ok)
        memcpy(Block + Size, Extra, sizeof(Extra));

    return Ok;
}

static bool
PtyOpen(pty* Pty, alloc* Scratch, uint32_t Cols, uint32_t Rows, const char* Command)
{
    DASSERT(Pty->Pending);

    uint8_t* Mark = Scratch->At;
    wchar_t* Shell = PUSH_ALLOC_UNINITIALIZED(Scratch, wchar_t, PTY_COMMAND_CAPACITY);
    DWORD Length = SearchPathW(nullptr, L"pwsh.exe", nullptr, PTY_COMMAND_CAPACITY, Shell, nullptr);
    if (!Length || Length >= PTY_COMMAND_CAPACITY) {
        fprintf(stderr, "nyla-term-backend: cannot find pwsh.exe; install PowerShell 7 and add it to PATH\n");
        Scratch->At = Mark;

        return false;
    }

    if (!LoadConpty(Scratch)) {
        fprintf(stderr, "nyla-term-backend: cannot load bundled conpty.dll (Windows error %lu)\n", GetLastError());
        Scratch->At = Mark;

        return false;
    }

    HANDLE Input = INVALID_HANDLE_VALUE;
    HANDLE Output = INVALID_HANDLE_VALUE;
    bool Ok = PipePair(&Pty->Input, &Input, true) && PipePair(&Pty->Output, &Output, false);
    Ok = Ok && AttachBackendPipe(Pty->Work.Iocp, Pty->Input) && AttachBackendPipe(Pty->Work.Iocp, Pty->Output);
    COORD Size{(SHORT)Cols, (SHORT)Rows};
    Ok = Ok && SUCCEEDED(Conpty.Create(Size, Input, Output, 0, &Pty->Console));

    SIZE_T AttributeSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &AttributeSize);
    STARTUPINFOEXW Start{};
    Start.StartupInfo.cb = sizeof(Start);
    Start.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    Start.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)PushAlloc(Scratch, AttributeSize, 1, 16);
    bool Initialized = InitializeProcThreadAttributeList(Start.lpAttributeList, 1, 0, &AttributeSize) != 0;
    Ok = Ok && Initialized && UpdateProcThreadAttribute(Start.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
                                                        Pty->Console, sizeof(Pty->Console), nullptr, nullptr);

    wchar_t* Line = PUSH_ALLOC(Scratch, wchar_t, 32768);
    wchar_t* Wide = PUSH_ALLOC(Scratch, wchar_t, 32768);
    int Count = swprintf(Wide, 32768,
                        L"$OutputEncoding = [Console]::InputEncoding = [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)\n"
                        L"if ($PSStyle.FileInfo.Directory -eq \"`e[44;1m\") { $PSStyle.FileInfo.Directory = \"`e[34;1m\" }\n");
    Ok = Ok && Count > 0 && Count < 32768;
    if (Ok && Command)
        Ok = WidePath(Command, Wide + Count, 32768 - Count);

    uint32_t LineSize = 0;
    Ok = Ok && AppendArgument(Line, 32768, &LineSize, Shell) &&
         AppendArgument(Line, 32768, &LineSize, (wchar_t*)L"-NoLogo");
    if (!Command)
        Ok = Ok && AppendArgument(Line, 32768, &LineSize, (wchar_t*)L"-NoExit");

    Ok = Ok && AppendArgument(Line, 32768, &LineSize, (wchar_t*)L"-Command") &&
         AppendArgument(Line, 32768, &LineSize, Wide);

    wchar_t* Environment = PUSH_ALLOC(Scratch, wchar_t, 65536);
    Ok = Ok && BuildChildEnvironment(Environment, 65536);

    Pty->Job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION Limit{};
    Limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    Ok = Ok && Pty->Job && SetInformationJobObject(Pty->Job, JobObjectExtendedLimitInformation, &Limit, sizeof(Limit));
    PROCESS_INFORMATION Process{};
    Ok = Ok && CreateProcessW(Shell, Line, nullptr, nullptr, false,
                              EXTENDED_STARTUPINFO_PRESENT | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT, Environment,
                              nullptr, &Start.StartupInfo, &Process);
    if (Ok) {
        Pty->Process = Process.hProcess;
        Ok = AssignProcessToJobObject(Pty->Job, Process.hProcess) && ResumeThread(Process.hThread) != (DWORD)-1 &&
             SUCCEEDED(Conpty.Release(Pty->Console));
        if (!Ok)
            TerminateProcess(Process.hProcess, 1);

        CloseHandle(Process.hThread);
    }

    if (Initialized)
        DeleteProcThreadAttributeList(Start.lpAttributeList);

    if (Input != INVALID_HANDLE_VALUE)
        CloseHandle(Input);

    if (Output != INVALID_HANDLE_VALUE)
        CloseHandle(Output);

    Scratch->At = Mark;
    if (!Ok) {
        PtyClose(Pty);

        return false;
    }

    Pty->Eof = false;
    Pty->Begin = Pty->End = 0;
    QueueBackendWork(&Pty->Work);

    return true;
}

static void
PtyResize(pty* Pty, uint32_t Cols, uint32_t Rows)
{
    if (Pty->Console)
        Conpty.Resize(Pty->Console, COORD{(SHORT)Cols, (SHORT)Rows});
}

static uint32_t
PtyRead(pty* Pty, uint8_t* Buffer, uint32_t Capacity)
{
    if (Pty->Eof)
        return 0;

    int32_t Size = BackendPipeTransfer(Pty->Output, &Pty->Work, &Pty->Read, Buffer, Capacity, false);
    if (Size < 0)
        Pty->Eof = true;

    return Size > 0 ? (uint32_t)Size : 0;
}

static uint32_t
PtyWrite(pty* Pty, byteview Bytes)
{
    if (Pty->Eof)
        return 0;

    int32_t Size = BackendPipeTransfer(Pty->Input, &Pty->Work, &Pty->Write, Bytes.Data, (uint32_t)Bytes.Size, true);

    return Size > 0 ? (uint32_t)Size : 0;
}

static void
PtyDefaultName(char* Name, uint32_t Capacity)
{
    snprintf(Name, Capacity, "pwsh");
}

static uint32_t
PtyForegroundPid(pty* Pty)
{
    return Pty->Process ? (uint32_t)GetProcessId(Pty->Process) : 0;
}

static bool
PtyForegroundName(pty* Pty, alloc* Scratch, uint32_t Pid, char* Name, uint32_t Capacity)
{
    uint8_t* Mark = Scratch->At;
    wchar_t* Path = PUSH_ALLOC_UNINITIALIZED(Scratch, wchar_t, PTY_COMMAND_CAPACITY);
    DWORD Size = PTY_COMMAND_CAPACITY;
    bool Found = Pty->Process && QueryFullProcessImageNameW(Pty->Process, 0, Path, &Size);
    if (Found) {
        wchar_t* Base = wcsrchr(Path, '\\');
        Base = Base ? Base + 1 : Path;
        wchar_t* Extension = wcsrchr(Base, '.');
        if (Extension)
            *Extension = 0;

        Found = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, Base, -1, Name, Capacity, nullptr, nullptr) > 0;
    }

    Scratch->At = Mark;

    return Found;
}

static void
PtyBindWork(pty* Pty, backend_transport* Transport, uint32_t Index)
{
    Pty->Work.Iocp  = &Transport->Iocp;
    Pty->Work.Kind  = BackendWorkPty;
    Pty->Work.Index = Index;
}
