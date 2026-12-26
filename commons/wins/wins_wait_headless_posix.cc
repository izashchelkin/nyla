static void
WinWaitSource(uint64_t Now, uint64_t Deadline, window_wait_source* Source)
{
    pollfd Fd{Source ? (int)Source->Handle : -1,
              (short)(Source ? (Source->Read ? POLLIN : 0) | (Source->Write ? POLLOUT : 0) : 0), 0};
    poll(&Fd, 1, (int)WinWaitTimeoutMs(Now, Deadline));
}
