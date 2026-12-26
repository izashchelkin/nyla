static uint64_t
IoUringUserData(uint32_t Event, uint32_t Index, uint32_t Tag)
{
    return ((uint64_t)Event << 56) | ((uint64_t)Index << 32) | Tag;
}

static void
IoUringInit()
{
    io_uring* Ring = &Wm->IoUring;
    io_uring_params Params{};
    Params.flags = IORING_SETUP_SINGLE_ISSUER | IORING_SETUP_DEFER_TASKRUN | IORING_SETUP_TASKRUN_FLAG |
                   IORING_SETUP_SUBMIT_ALL;
    Ring->Fd = (int)syscall(SYS_io_uring_setup, IO_URING_ENTRIES, &Params);
    ASSERT_ALWAYS(Ring->Fd >= 0, "io_uring_setup failed: %s", strerror(errno));

    uint32_t Features = IORING_FEAT_SINGLE_MMAP | IORING_FEAT_NODROP | IORING_FEAT_EXT_ARG | IORING_FEAT_CQE_SKIP;
    ASSERT_ALWAYS((Params.features & Features) == Features, "the kernel's io_uring is too old");
    Ring->EnterFlags = Params.features & IORING_FEAT_NO_IOWAIT ? IORING_ENTER_NO_IOWAIT : 0;

    uint64_t SubmitSize = Params.sq_off.array + Params.sq_entries * sizeof(uint32_t);
    uint64_t CompleteSize = Params.cq_off.cqes + Params.cq_entries * sizeof(io_uring_cqe);
    void* Rings = mmap(nullptr, MAX(SubmitSize, CompleteSize), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE,
                       Ring->Fd, IORING_OFF_SQ_RING);
    void* Entries = mmap(nullptr, Params.sq_entries * sizeof(io_uring_sqe), PROT_READ | PROT_WRITE,
                         MAP_SHARED | MAP_POPULATE, Ring->Fd, IORING_OFF_SQES);
    ASSERT_ALWAYS(Rings != MAP_FAILED && Entries != MAP_FAILED);

    uint8_t* Base = (uint8_t*)Rings;
    Ring->SubmitHead    = (uint32_t*)(Base + Params.sq_off.head);
    Ring->SubmitTail    = (uint32_t*)(Base + Params.sq_off.tail);
    Ring->SubmitFlags   = (uint32_t*)(Base + Params.sq_off.flags);
    Ring->SubmitEntries = (io_uring_sqe*)Entries;
    Ring->SubmitCount   = Params.sq_entries;

    Ring->CompleteHead    = (uint32_t*)(Base + Params.cq_off.head);
    Ring->CompleteTail    = (uint32_t*)(Base + Params.cq_off.tail);
    Ring->CompleteEntries = (io_uring_cqe*)(Base + Params.cq_off.cqes);
    Ring->CompleteMask    = Params.cq_entries - 1;

    uint32_t* Array = (uint32_t*)(Base + Params.sq_off.array);
    for (uint32_t i = 0; i < Params.sq_entries; ++i)
        Array[i] = i;
}

static void
IoUringEnter(uint64_t WaitNs)
{
    io_uring* Ring = &Wm->IoUring;
    AtomicStore32(Ring->SubmitTail, Ring->Tail);

    __kernel_timespec Wait{(int64_t)(WaitNs / 1000000000), (int64_t)(WaitNs % 1000000000)};
    io_uring_getevents_arg Arg{};
    Arg.ts = WaitNs == UINT64_MAX ? 0 : (uint64_t)&Wait;

    uint32_t Pending = Ring->Tail - AtomicLoad32(Ring->SubmitHead);
    uint32_t Flags = IORING_ENTER_GETEVENTS | IORING_ENTER_EXT_ARG | Ring->EnterFlags;
    long Result = syscall(SYS_io_uring_enter, Ring->Fd, Pending, WaitNs ? 1 : 0, Flags, &Arg, sizeof(Arg));
    ASSERT_ALWAYS(Result >= 0 || errno == ETIME || errno == EINTR || errno == EBUSY || errno == EAGAIN,
                  "io_uring_enter failed: %s", strerror(errno));
}

static void
IoUringComplete(uint64_t UserData, int32_t Result)
{
    io_uring* Ring = &Wm->IoUring;
    uint32_t Event = (uint32_t)(UserData >> 56);
    uint32_t Index = (uint32_t)(UserData >> 32) & 0xFFFFFF;
    uint32_t Tag = (uint32_t)UserData;

    switch (Event) {
    case IoUringEvent_None: {
        return;
    } break;

    case IoUringEvent_Gpu: {
        if (Tag != Wm->GpuFenceTag)
            return;

        Ring->Ready |= 1u << Event;
    } break;

    case IoUringEvent_Accept: {
        Ring->Watched &= ~(1u << Event);
        Ring->Ready |= 1u << Event;
        Wm->Accepted = Result;
    } break;

    case IoUringEvent_Receive: {
        Wm->Connections[Index].Receive = IoUringRequest_Done;
        Wm->Connections[Index].Received = Result;
    } break;

    case IoUringEvent_Send: {
        Wm->Connections[Index].Send = IoUringRequest_Done;
        Wm->Connections[Index].Sent = Result;
        return;
    } break;

    case IoUringEvent_SyncWait: {
        Wm->Connections[Index].SyncWait = IoUringRequest_Done;
    } break;

    case IoUringEvent_Hangup: {
        Wm->Connections[Index].Hangup = IoUringRequest_Done;
    } break;

    case IoUringEvent_SystemLoad: {
        system_load* Load = &Wm->SystemLoad;
        Load->Texts[Index][MAX(Result, 0)] = 0;
        if (--Load->Reading)
            return;

        Ring->Ready |= 1u << Event;
    } break;

    case IoUringEvent_MenuProbe: {
        Wm->Menu.Probes[Index].State = IoUringRequest_Done;
        Wm->Menu.Probes[Index].Result = Result;
        Ring->Ready |= 1u << Event;
    } break;

    default: {
        Ring->Watched &= ~(1u << Event);
        if (Result > 0 && (Result & POLLIN))
            Ring->Ready |= 1u << Event;
    } break;
    }

    Ring->Reaped = true;
}

static void
IoUringReap()
{
    io_uring* Ring = &Wm->IoUring;
    uint32_t Head = *Ring->CompleteHead;
    uint32_t Tail = AtomicLoad32(Ring->CompleteTail);

    for (; Head != Tail; ++Head) {
        io_uring_cqe* Entry = &Ring->CompleteEntries[Head & Ring->CompleteMask];
        IoUringComplete(Entry->user_data, Entry->res);
    }

    AtomicStore32(Ring->CompleteHead, Head);
}

static io_uring_sqe*
IoUringPush(uint32_t Event, uint32_t Index, uint32_t Tag)
{
    io_uring* Ring = &Wm->IoUring;
    while (Ring->Tail - AtomicLoad32(Ring->SubmitHead) == Ring->SubmitCount) {
        IoUringEnter(0);
        IoUringReap();
    }

    io_uring_sqe* Entry = &Ring->SubmitEntries[Ring->Tail++ & (Ring->SubmitCount - 1)];
    memset(Entry, 0, sizeof(*Entry));
    Entry->user_data = IoUringUserData(Event, Index, Tag);

    return Entry;
}

static void
IoUringClose(int Fd)
{
    io_uring_sqe* Entry = IoUringPush(IoUringEvent_None, 0, 0);
    Entry->opcode = IORING_OP_CLOSE;
    Entry->flags  = IOSQE_ASYNC | IOSQE_CQE_SKIP_SUCCESS;
    Entry->fd     = Fd;
}

static void
IoUringCancel(uint32_t Event, uint32_t Index)
{
    io_uring_sqe* Entry = IoUringPush(IoUringEvent_None, 0, 0);
    Entry->opcode = IORING_OP_ASYNC_CANCEL;
    Entry->flags  = IOSQE_CQE_SKIP_SUCCESS;
    Entry->fd     = -1;
    Entry->addr   = IoUringUserData(Event, Index, 0);
}

static void
IoUringPoll(uint32_t Event, uint32_t Index, uint32_t Tag, int Fd, uint32_t PollEvents)
{
    io_uring_sqe* Entry = IoUringPush(Event, Index, Tag);
    Entry->opcode        = IORING_OP_POLL_ADD;
    Entry->fd            = Fd;
    Entry->poll32_events = PollEvents;
}

static void
IoUringWatch(uint32_t Event, int Fd)
{
    io_uring* Ring = &Wm->IoUring;
    if (Fd < 0 || (Ring->Watched & (1u << Event)))
        return;

    Ring->Watched |= 1u << Event;
    IoUringPoll(Event, 0, 0, Fd, POLLIN);
}

static bool
IoUringTake(uint32_t Event)
{
    io_uring* Ring = &Wm->IoUring;
    bool Ready = Ring->Ready & (1u << Event);
    Ring->Ready &= ~(1u << Event);

    return Ready;
}

static bool
IoUringEventWaiting()
{
    io_uring* Ring = &Wm->IoUring;

    return Ring->Reaped || AtomicLoad32(Ring->CompleteTail) != *Ring->CompleteHead ||
           (AtomicLoad32(Ring->SubmitFlags) & (IORING_SQ_TASKRUN | IORING_SQ_CQ_OVERFLOW));
}

static void
IoUringFlush()
{
    io_uring* Ring = &Wm->IoUring;
    if (Ring->Tail != AtomicLoad32(Ring->SubmitHead))
        IoUringEnter(0);

    IoUringReap();
}
