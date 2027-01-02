static bool
PipePair(int* Pipe)
{
    if (pipe(Pipe))
        return false;

    fcntl(Pipe[0], F_SETFD, FD_CLOEXEC);
    fcntl(Pipe[1], F_SETFD, FD_CLOEXEC);

    return true;
}
