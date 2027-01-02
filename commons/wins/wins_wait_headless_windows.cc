static void
WinWaitSource(uint64_t Now, uint64_t Deadline, window_wait_source* Source)
{
    DWORD Timeout = WinWaitTimeoutMs(Now, Deadline);

    if (Source)
        WaitForSingleObject((HANDLE)Source->Handle, Timeout);
    else
        Sleep(Timeout);
}
