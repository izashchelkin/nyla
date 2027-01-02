static void
WinWaitEvents(uint64_t Now, uint64_t Deadline, window_wait_source* Source)
{
    WinProgressClipboard();

    if (WinState->ClipboardData && (WinState->ClipboardData->Result == WindowClipboard_Ready ||
                             WinState->ClipboardData->Result == WindowClipboard_Failed))
        return;

    WinWaitSource(Now, Deadline, Source);
}
