static void
PtyFlush(pty* Pty)
{
    while (Pty->Begin < Pty->End) {
        uint32_t Written = PtyWrite(Pty, byteview{Pty->Pending + Pty->Begin, Pty->End - Pty->Begin});
        if (!Written)
            break;

        Pty->Begin += Written;
    }

    if (Pty->Begin == Pty->End)
        Pty->Begin = Pty->End = 0;
}

static bool
PtyQueue(pty* Pty, byteview Bytes)
{
    DASSERT(Pty->Pending);

    PtyFlush(Pty);
    if (Bytes.Size > PTY_QUEUE_CAPACITY - (Pty->End - Pty->Begin))
        return false;

    if (Bytes.Size > PTY_QUEUE_CAPACITY - Pty->End) {
        memmove(Pty->Pending, Pty->Pending + Pty->Begin, Pty->End - Pty->Begin);
        Pty->End -= Pty->Begin;
        Pty->Begin = 0;
    }

    memcpy(Pty->Pending + Pty->End, Bytes.Data, Bytes.Size);
    Pty->End += (uint32_t)Bytes.Size;
    PtyFlush(Pty);

    return true;
}
