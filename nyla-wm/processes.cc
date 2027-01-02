static void
ReapChildren()
{
    int Status = 0;
    while (waitpid(-1, &Status, WNOHANG) > 0)
        continue;
}

static void
ReadSignals()
{
    signalfd_siginfo Signal{};
    while (read(App->SignalFd, &Signal, sizeof(Signal)) == sizeof(Signal)) {
        if (Signal.ssi_signo != SIGCHLD)
            exit(0);

        ReapChildren();
    }
}
