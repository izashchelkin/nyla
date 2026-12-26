static void
WinWaitEvents(uint64_t Now, uint64_t Deadline, window_wait_source* Source)
{
    WinProgressClipboard();

    if (WinClipboardData && (WinClipboardData->Result == WindowClipboard_Ready ||
                             WinClipboardData->Result == WindowClipboard_Failed))
        return;

    WinWaitSource(Now, Deadline, Source);
}
