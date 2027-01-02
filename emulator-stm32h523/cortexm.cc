#define CORTEXM_EXCEPTIONS 176
#define CORTEXM_IRQS       (CORTEXM_EXCEPTIONS - 16)

#define CORTEXM_NMI       2
#define CORTEXM_HARDFAULT 3
#define CORTEXM_SVCALL    11
#define CORTEXM_PENDSV    14
#define CORTEXM_SYSTICK   15

#define CORTEXM_EXIT_HALT 3

#define CORTEXM_ENTRY  20
#define CORTEXM_RETURN 10
#define CORTEXM_QUEUE  12

struct cortexm
{
    uint32_t R[16];
    uint32_t NextPc;
    uint32_t N;
    uint32_t Z;
    uint32_t C;
    uint32_t V;
    uint32_t Q;
    uint32_t Ge;
    uint32_t It;
    uint32_t InIt;
    uint32_t Ipsr;
    uint32_t OtherSp;
    uint32_t Control;
    uint32_t Primask;
    uint32_t Faultmask;
    uint32_t Basepri;
    uint32_t Msplim;
    uint32_t Psplim;
    bool     Exclusive;
    bool     Sleeping;
    bool     Halted;
    int      ExitCode;
    uint64_t Cycles;
    uint32_t Stall;
    uint64_t At;
    uint64_t BusCycle;
    uint64_t Hold;
    uint64_t Drain;
    uint64_t Loaded;
    uint64_t Ready[16];
    uint32_t FetchBase;
    uint32_t FetchSpan;
    uint32_t FetchAddr;
    uint64_t FetchReady[4];
    uint64_t FetchHold;
    uint64_t Jump;
    bool     Accessed;
    bool     Branched;
    bool     Flagged;
    bool     Paired;

    uint8_t  Pending[CORTEXM_EXCEPTIONS];
    uint8_t  Active[CORTEXM_EXCEPTIONS];
    uint8_t  Enabled[CORTEXM_EXCEPTIONS];
    uint8_t  Priority[CORTEXM_EXCEPTIONS];
    uint32_t PendingCount;

    uint32_t Vtor;
    uint32_t Aircr;
    uint32_t Scr;
    uint32_t Ccr;
    uint32_t Shcsr;
    uint32_t Cpacr;
    uint32_t Demcr;
    uint32_t DwtCtrl;
    uint32_t SystCsr;
    uint32_t SystRvr;
    uint32_t SystCvr;

    char     Output[256];
    uint32_t OutputLength;
    char     Console[4 << 10];
    uint32_t ConsoleLength;
    char     HaltReason[256];
};

static void
CortexmHalt(cortexm* Cpu, const char* Format, ...)
{
    if (Cpu->Halted)
        return;

    va_list Args;
    va_start(Args, Format);
    vsnprintf(Cpu->HaltReason, sizeof(Cpu->HaltReason), Format, Args);
    va_end(Args);

    LOG("cortexm: halt at pc %08x after %" PRIu64 " cycles: %s", Cpu->R[15], Cpu->Cycles, Cpu->HaltReason);
    Cpu->Halted   = true;
    Cpu->ExitCode = CORTEXM_EXIT_HALT;
}

static void
CortexmPend(cortexm* Cpu, uint32_t Exception)
{
    DASSERT(Exception < CORTEXM_EXCEPTIONS);

    Cpu->PendingCount      += !Cpu->Pending[Exception];
    Cpu->Pending[Exception] = 1;
}

static void
CortexmUnpend(cortexm* Cpu, uint32_t Exception)
{
    DASSERT(Exception < CORTEXM_EXCEPTIONS);

    Cpu->PendingCount      -= Cpu->Pending[Exception];
    Cpu->Pending[Exception] = 0;
}

static void
CortexmIrq(cortexm* Cpu, uint32_t Irq)
{
    CortexmPend(Cpu, 16 + Irq);
}

static int32_t
CortexmGroupPriority(cortexm* Cpu, uint32_t Priority)
{
    uint32_t Group = (Cpu->Aircr >> 8) & 7;

    return (int32_t)(Priority & (0xFFu << (Group + 1)) & 0xFF);
}

static int32_t
CortexmExceptionPriority(cortexm* Cpu, uint32_t Exception)
{
    if (Exception == CORTEXM_NMI)
        return -2;

    if (Exception == CORTEXM_HARDFAULT)
        return -1;

    return CortexmGroupPriority(Cpu, Cpu->Priority[Exception]);
}

static int32_t
CortexmExecutionPriority(cortexm* Cpu, bool Masks)
{
    int32_t Priority = 256;

    for (uint32_t i = 2; i < CORTEXM_EXCEPTIONS; ++i) {
        if (Cpu->Active[i])
            Priority = MIN(Priority, CortexmExceptionPriority(Cpu, i));
    }

    if (!Masks)
        return Priority;

    if (Cpu->Basepri)
        Priority = MIN(Priority, CortexmGroupPriority(Cpu, Cpu->Basepri));

    if (Cpu->Primask)
        Priority = MIN(Priority, 0);

    if (Cpu->Faultmask)
        Priority = MIN(Priority, -1);

    return Priority;
}

static uint32_t
CortexmPendingException(cortexm* Cpu, int32_t* Priority)
{
    uint32_t Best = 0;
    *Priority = 256;

    for (uint32_t i = 2; i < CORTEXM_EXCEPTIONS; ++i) {
        if (!Cpu->Pending[i] || (i >= 16 && !Cpu->Enabled[i]))
            continue;

        int32_t Candidate = CortexmExceptionPriority(Cpu, i);
        if (Candidate < *Priority) {
            *Priority = Candidate;
            Best = i;
        }
    }

    return Best;
}

static bool
CortexmUsesPsp(cortexm* Cpu)
{
    return !Cpu->Ipsr && (Cpu->Control & 2);
}

static void
CortexmSetMode(cortexm* Cpu, uint32_t Ipsr, uint32_t Control)
{
    bool Before = CortexmUsesPsp(Cpu);
    Cpu->Ipsr    = Ipsr;
    Cpu->Control = Control;

    if (CortexmUsesPsp(Cpu) != Before) {
        uint32_t Sp = Cpu->R[13];
        Cpu->R[13]   = Cpu->OtherSp;
        Cpu->OtherSp = Sp;
    }
}

static void
CortexmSysTick(cortexm* Cpu)
{
    if (!(Cpu->SystCsr & 1))
        return;

    if (!Cpu->SystCvr) {
        Cpu->SystCvr = Cpu->SystRvr;
        return;
    }

    if (--Cpu->SystCvr)
        return;

    Cpu->SystCsr |= 1u << 16;
    if (Cpu->SystCsr & 2)
        CortexmPend(Cpu, CORTEXM_SYSTICK);
}

static uint32_t
CortexmBits(uint8_t* Flags, uint32_t Word)
{
    uint32_t Bits = 0;

    for (uint32_t i = 0; i < 32; ++i) {
        uint32_t Exception = 16 + Word * 32 + i;
        if (Exception < CORTEXM_EXCEPTIONS && Flags[Exception])
            Bits |= 1u << i;
    }

    return Bits;
}

static uint32_t
CortexmScsWord(cortexm* Cpu, uint32_t Address)
{
    if (Address == 0xE0001000)
        return 0x40000000 | Cpu->DwtCtrl;

    if (Address == 0xE0001004)
        return (uint32_t)Cpu->BusCycle;

    uint32_t Offset = Address - 0xE000E000;
    if (Address < 0xE000E000 || Offset >= 0x1000) {
        CortexmHalt(Cpu, "read of unknown system register %08x", Address);
        return 0;
    }

    if (Offset >= 0x100 && Offset < 0x140)
        return CortexmBits(Cpu->Enabled, (Offset - 0x100) / 4);

    if (Offset >= 0x180 && Offset < 0x1C0)
        return CortexmBits(Cpu->Enabled, (Offset - 0x180) / 4);

    if (Offset >= 0x200 && Offset < 0x240)
        return CortexmBits(Cpu->Pending, (Offset - 0x200) / 4);

    if (Offset >= 0x280 && Offset < 0x2C0)
        return CortexmBits(Cpu->Pending, (Offset - 0x280) / 4);

    if (Offset >= 0x300 && Offset < 0x340)
        return CortexmBits(Cpu->Active, (Offset - 0x300) / 4);

    if (Offset >= 0x400 && Offset < 0x400 + CORTEXM_IRQS)
        return *(uint32_t*)(Cpu->Priority + 16 + Offset - 0x400);

    if (Offset >= 0xD18 && Offset < 0xD24)
        return *(uint32_t*)(Cpu->Priority + 4 + Offset - 0xD18);

    if (Offset >= 0xFD0)
        return 0;

    switch (Offset) {
        case 0x004: {
            return CORTEXM_IRQS / 32 - 1;
        } break;

        case 0x010: {
            uint32_t Csr = Cpu->SystCsr;
            Cpu->SystCsr &= ~(1u << 16);
            return Csr;
        } break;

        case 0x014: {
            return Cpu->SystRvr;
        } break;

        case 0x018: {
            return Cpu->SystCvr;
        } break;

        case 0x01C: {
            return 0x001003E8;
        } break;

        case 0xD00: {
            return 0x410FD214;
        } break;

        case 0xD04: {
            int32_t Priority = 0;
            uint32_t Pending = CortexmPendingException(Cpu, &Priority);
            bool Irq = false;

            for (uint32_t i = 16; i < CORTEXM_EXCEPTIONS; ++i)
                Irq |= Cpu->Pending[i] != 0;

            return Cpu->Ipsr | Pending << 12 | (uint32_t)Irq << 22 | (uint32_t)Cpu->Pending[CORTEXM_SYSTICK] << 26 |
                (uint32_t)Cpu->Pending[CORTEXM_PENDSV] << 28 | (uint32_t)Cpu->Pending[CORTEXM_NMI] << 31;
        } break;

        case 0xD08: {
            return Cpu->Vtor;
        } break;

        case 0xD0C: {
            return 0xFA052000 | (Cpu->Aircr & 0x700);
        } break;

        case 0xD10: {
            return Cpu->Scr;
        } break;

        case 0xD14: {
            return Cpu->Ccr;
        } break;

        case 0xD24: {
            return Cpu->Shcsr;
        } break;

        case 0xD28:
        case 0xD2C:
        case 0xD30:
        case 0xD34:
        case 0xD38: {
            return 0;
        } break;

        case 0xD88: {
            return Cpu->Cpacr;
        } break;

        case 0xDFC: {
            return Cpu->Demcr;
        } break;

        default: {
            CortexmHalt(Cpu, "read of unknown system register %08x", Address);
        } break;
    }

    return 0;
}

static uint32_t
CortexmScsRead(cortexm* Cpu, uint32_t Address, uint32_t Size)
{
    uint32_t Word = CortexmScsWord(Cpu, Address & ~3u);
    uint32_t Shift = (Address & 3) * 8;

    if (Size == 4)
        return Word;

    return (Word >> Shift) & ((1u << (Size * 8)) - 1);
}

static void
CortexmSetBits(cortexm* Cpu, uint8_t* Flags, uint32_t Word, uint32_t Value, uint8_t To)
{
    for (uint32_t i = 0; i < 32; ++i) {
        uint32_t Exception = 16 + Word * 32 + i;
        if (Exception >= CORTEXM_EXCEPTIONS || !((Value >> i) & 1))
            continue;

        if (Flags == Cpu->Pending && To) {
            CortexmPend(Cpu, Exception);
        } else if (Flags == Cpu->Pending) {
            CortexmUnpend(Cpu, Exception);
        } else {
            Flags[Exception] = To;
        }
    }
}

static void
CortexmScsWrite(cortexm* Cpu, uint32_t Address, uint32_t Value, uint32_t Size)
{
    uint32_t Offset = Address - 0xE000E000;

    if (Address >= 0xE000E000 && Offset >= 0x400 && Offset < 0x400 + CORTEXM_IRQS) {
        for (uint32_t i = 0; i < Size && Offset - 0x400 + i < CORTEXM_IRQS; ++i)
            Cpu->Priority[16 + Offset - 0x400 + i] = (uint8_t)((Value >> (i * 8)) & 0xF0);
        return;
    }

    if (Address >= 0xE000E000 && Offset >= 0xD18 && Offset < 0xD24) {
        for (uint32_t i = 0; i < Size && Offset - 0xD18 + i < 12; ++i)
            Cpu->Priority[4 + Offset - 0xD18 + i] = (uint8_t)((Value >> (i * 8)) & 0xF0);
        return;
    }

    if (Size != 4 || (Address & 3)) {
        CortexmHalt(Cpu, "%u byte write of system register %08x", Size, Address);
        return;
    }

    if (Address == 0xE0001000) {
        Cpu->DwtCtrl = Value;
        return;
    }

    if (Address == 0xE0001004)
        return;

    if (Address < 0xE000E000 || Offset >= 0x1000) {
        CortexmHalt(Cpu, "write of unknown system register %08x = %08x", Address, Value);
        return;
    }

    if (Offset >= 0x100 && Offset < 0x140) {
        CortexmSetBits(Cpu, Cpu->Enabled, (Offset - 0x100) / 4, Value, 1);
        return;
    }

    if (Offset >= 0x180 && Offset < 0x1C0) {
        CortexmSetBits(Cpu, Cpu->Enabled, (Offset - 0x180) / 4, Value, 0);
        return;
    }

    if (Offset >= 0x200 && Offset < 0x240) {
        CortexmSetBits(Cpu, Cpu->Pending, (Offset - 0x200) / 4, Value, 1);
        return;
    }

    if (Offset >= 0x280 && Offset < 0x2C0) {
        CortexmSetBits(Cpu, Cpu->Pending, (Offset - 0x280) / 4, Value, 0);
        return;
    }

    switch (Offset) {
        case 0x010: {
            Cpu->SystCsr = (Cpu->SystCsr & (1u << 16)) | (Value & 7);
        } break;

        case 0x014: {
            Cpu->SystRvr = Value & 0xFFFFFF;
        } break;

        case 0x018: {
            Cpu->SystCvr  = 0;
            Cpu->SystCsr &= ~(1u << 16);
        } break;

        case 0xD04: {
            if (Value & (1u << 31))
                CortexmPend(Cpu, CORTEXM_NMI);

            if (Value & (1u << 28))
                CortexmPend(Cpu, CORTEXM_PENDSV);

            if (Value & (1u << 27))
                CortexmUnpend(Cpu, CORTEXM_PENDSV);

            if (Value & (1u << 26))
                CortexmPend(Cpu, CORTEXM_SYSTICK);

            if (Value & (1u << 25))
                CortexmUnpend(Cpu, CORTEXM_SYSTICK);
        } break;

        case 0xD08: {
            Cpu->Vtor = Value & ~0x7Fu;
        } break;

        case 0xD0C: {
            if ((Value >> 16) != 0x05FA)
                break;

            if (Value & 4) {
                CortexmHalt(Cpu, "system reset requested");
                break;
            }

            Cpu->Aircr = Value & 0x700;
        } break;

        case 0xD10: {
            Cpu->Scr = Value;
        } break;

        case 0xD14: {
            Cpu->Ccr = Value | 0x201;
        } break;

        case 0xD24: {
            Cpu->Shcsr = Value;
        } break;

        case 0xD28:
        case 0xD2C: {
        } break;

        case 0xD88: {
            Cpu->Cpacr = Value;
        } break;

        case 0xDFC: {
            Cpu->Demcr = Value;
        } break;

        case 0xF00: {
            if (16 + (Value & 0x1FF) < CORTEXM_EXCEPTIONS)
                CortexmPend(Cpu, 16 + (Value & 0x1FF));
        } break;

        default: {
            CortexmHalt(Cpu, "write of unknown system register %08x = %08x", Address, Value);
        } break;
    }
}
