static bool
PipePair(int* Pipe)
{
    return !pipe2(Pipe, O_CLOEXEC);
}
