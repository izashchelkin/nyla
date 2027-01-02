#define CORTEXM_LSL 0
#define CORTEXM_LSR 1
#define CORTEXM_ASR 2
#define CORTEXM_ROR 3
#define CORTEXM_RRX 4

static uint32_t
CortexmReg(cortexm* Cpu, uint32_t Register)
{
    Cpu->At = MAX(Cpu->At, Cpu->Ready[Register]);
    return Cpu->R[Register];
}

static uint32_t
CortexmGet(cortexm* Cpu, uint32_t Register)
{
    return Register == 15 ? Cpu->R[15] + 4 : CortexmReg(Cpu, Register);
}

static void
CortexmFlush(cortexm* Cpu, uint32_t Address, uint64_t Hold)
{
    Cpu->FetchBase = Address & ~3u;
    Cpu->FetchSpan = Cpu->FetchBase;
    Cpu->FetchAddr = Cpu->FetchBase;
    Cpu->FetchHold = Hold;
}

static uint32_t
CortexmLiteralBase(cortexm* Cpu)
{
    return (Cpu->R[15] + 4) & ~3u;
}

static uint32_t
CortexmFlags(cortexm* Cpu)
{
    return Cpu->N << 31 | Cpu->Z << 30 | Cpu->C << 29 | Cpu->V << 28 | Cpu->Q << 27 | Cpu->Ge << 16;
}

static void
CortexmSetFlags(cortexm* Cpu, uint32_t Value)
{
    Cpu->Flagged = true;
    Cpu->N       = (Value >> 31) & 1;
    Cpu->Z       = (Value >> 30) & 1;
    Cpu->C       = (Value >> 29) & 1;
    Cpu->V       = (Value >> 28) & 1;
    Cpu->Q       = (Value >> 27) & 1;
}

static void
CortexmNz(cortexm* Cpu, uint32_t Value)
{
    Cpu->Flagged = true;
    Cpu->N       = Value >> 31;
    Cpu->Z       = Value == 0;
}

static uint32_t
CortexmAddWithCarry(cortexm* Cpu, uint32_t X, uint32_t Y, uint32_t Carry, bool SetFlags)
{
    uint64_t Wide = (uint64_t)X + Y + Carry;
    uint32_t Result = (uint32_t)Wide;

    if (SetFlags) {
        CortexmNz(Cpu, Result);
        Cpu->C = (uint32_t)(Wide >> 32);
        Cpu->V = ((X ^ Result) & (Y ^ Result)) >> 31;
    }

    return Result;
}

static uint32_t
CortexmShift(uint32_t Value, uint32_t Type, uint32_t Amount, uint32_t CarryIn, uint32_t* CarryOut)
{
    *CarryOut = CarryIn;

    if (Type == CORTEXM_RRX) {
        *CarryOut = Value & 1;
        return CarryIn << 31 | Value >> 1;
    }

    if (!Amount)
        return Value;

    switch (Type) {
        case CORTEXM_LSL: {
            if (Amount < 32) {
                *CarryOut = (Value >> (32 - Amount)) & 1;
                return Value << Amount;
            }

            *CarryOut = Amount == 32 ? Value & 1 : 0;
        } break;

        case CORTEXM_LSR: {
            if (Amount < 32) {
                *CarryOut = (Value >> (Amount - 1)) & 1;
                return Value >> Amount;
            }

            *CarryOut = Amount == 32 ? Value >> 31 : 0;
        } break;

        case CORTEXM_ASR: {
            if (Amount < 32) {
                *CarryOut = (uint32_t)((int32_t)Value >> (Amount - 1)) & 1;
                return (uint32_t)((int32_t)Value >> Amount);
            }

            *CarryOut = Value >> 31;
            return *CarryOut ? 0xFFFFFFFF : 0;
        } break;

        default: {
            uint32_t Rotate = Amount & 31;
            uint32_t Result = Rotate ? Value >> Rotate | Value << (32 - Rotate) : Value;
            *CarryOut = Result >> 31;
            return Result;
        } break;
    }

    return 0;
}

static uint32_t
CortexmImmShiftType(uint32_t Type, uint32_t Imm5, uint32_t* Amount)
{
    *Amount = Imm5;

    if ((Type == CORTEXM_LSR || Type == CORTEXM_ASR) && !Imm5)
        *Amount = 32;

    if (Type == CORTEXM_ROR && !Imm5)
        return CORTEXM_RRX;

    return Type;
}

static uint32_t
CortexmExpandImm(uint32_t Imm12, uint32_t CarryIn, uint32_t* CarryOut)
{
    uint32_t Imm8 = Imm12 & 0xFF;
    *CarryOut = CarryIn;

    if (!(Imm12 >> 10)) {
        switch ((Imm12 >> 8) & 3) {
            case 0: {
                return Imm8;
            } break;

            case 1: {
                return Imm8 << 16 | Imm8;
            } break;

            case 2: {
                return Imm8 << 24 | Imm8 << 8;
            } break;

            default: {
                return Imm8 << 24 | Imm8 << 16 | Imm8 << 8 | Imm8;
            } break;
        }
    }

    uint32_t Unrotated = 0x80 | (Imm12 & 0x7F);
    uint32_t Rotate = Imm12 >> 7;
    uint32_t Result = Unrotated >> Rotate | Unrotated << (32 - Rotate);
    *CarryOut = Result >> 31;

    return Result;
}

static bool
CortexmCondition(cortexm* Cpu, uint32_t Condition)
{
    bool Result = true;

    switch (Condition >> 1) {
        case 0: {
            Result = Cpu->Z;
        } break;

        case 1: {
            Result = Cpu->C;
        } break;

        case 2: {
            Result = Cpu->N;
        } break;

        case 3: {
            Result = Cpu->V;
        } break;

        case 4: {
            Result = Cpu->C && !Cpu->Z;
        } break;

        case 5: {
            Result = Cpu->N == Cpu->V;
        } break;

        case 6: {
            Result = Cpu->N == Cpu->V && !Cpu->Z;
        } break;

        default: {
        } break;
    }

    if ((Condition & 1) && Condition != 15)
        Result = !Result;

    return Result;
}

static uint32_t
CortexmLoad(cortexm* Cpu, uint32_t Address, uint32_t Size)
{
    Cpu->Loaded = BusAccess(Cpu, Address, false);
    return BusRead(Cpu, Address, Size);
}

static void
CortexmSetLoaded(cortexm* Cpu, uint32_t Register, uint32_t Value)
{
    Cpu->R[Register]     = Value;
    Cpu->Ready[Register] = Cpu->Loaded;
}

static void
CortexmProduct(cortexm* Cpu, uint32_t Register, uint32_t Value)
{
    Cpu->R[Register]     = Value;
    Cpu->Ready[Register] = Cpu->At + 2;
}

static void
CortexmStore(cortexm* Cpu, uint32_t Address, uint32_t Value, uint32_t Size)
{
    BusAccess(Cpu, Address, true);
    BusWrite(Cpu, Address, Value, Size);
}

static uint32_t
CortexmDivideCycles(uint32_t N, uint32_t M)
{
    if (!M || N < M)
        return 4;

    return 4 + (BitScanReverse32(N) - BitScanReverse32(M)) / 4;
}

static uint32_t
CortexmSignExtend(uint32_t Value, uint32_t Bits)
{
    uint32_t Shift = 32 - Bits;

    return (uint32_t)((int32_t)(Value << Shift) >> Shift);
}

static uint32_t
CortexmCount(uint32_t List)
{
    uint32_t Count = 0;

    for (uint32_t i = 0; i < 16; ++i)
        Count += (List >> i) & 1;

    return Count;
}

static uint32_t
CortexmSaturate(cortexm* Cpu, int64_t Value, uint32_t Bits, bool Unsigned)
{
    int64_t Max = Unsigned ? ((int64_t)1 << Bits) - 1 : ((int64_t)1 << (Bits - 1)) - 1;
    int64_t Min = Unsigned ? 0 : -((int64_t)1 << (Bits - 1));

    if (Value > Max) {
        Cpu->Q = 1;
        return (uint32_t)Max;
    }

    if (Value < Min) {
        Cpu->Q = 1;
        return (uint32_t)Min;
    }

    return (uint32_t)Value;
}

static void
CortexmReturn(cortexm* Cpu, uint32_t ExcReturn)
{
    uint32_t Exception = Cpu->Ipsr;
    bool Thread = ExcReturn & 8;
    bool Psp = ExcReturn & 4;

    if (!Cpu->Active[Exception]) {
        CortexmHalt(Cpu, "return from inactive exception %u", Exception);
        return;
    }

    if (!Thread && Psp) {
        CortexmHalt(Cpu, "bad exception return %08x", ExcReturn);
        return;
    }

    Cpu->Active[Exception] = 0;
    Cpu->Branched          = true;
    Cpu->At               += CORTEXM_RETURN - 1;
    CortexmSetMode(Cpu, Thread ? 0 : Exception, Thread ? (Cpu->Control & ~2u) | (uint32_t)Psp << 1 : Cpu->Control);

    uint32_t Sp = Cpu->R[13];
    uint32_t Frame[8];

    for (uint32_t i = 0; i < 8; ++i)
        Frame[i] = BusRead(Cpu, Sp + i * 4, 4);

    for (uint32_t i = 0; i < 4; ++i)
        Cpu->R[i] = Frame[i];

    Cpu->R[12]  = Frame[4];
    Cpu->R[14]  = Frame[5];
    Cpu->R[13]  = (Sp + 32) | ((Frame[7] >> 9) & 1) << 2;
    Cpu->NextPc = Frame[6] & ~1u;

    uint32_t Psr = Frame[7];
    CortexmSetFlags(Cpu, Psr);
    Cpu->Ge   = (Psr >> 16) & 15;
    Cpu->It   = ((Psr >> 25) & 3) | ((Psr >> 10) & 0x3F) << 2;
    Cpu->Ipsr = Psr & 0x1FF;

    if (Thread != !Cpu->Ipsr)
        CortexmHalt(Cpu, "exception return to %s with ipsr %u", Thread ? "thread" : "handler", Cpu->Ipsr);
}

static void
CortexmEnter(cortexm* Cpu, uint32_t Exception)
{
    uint32_t Sp = Cpu->R[13];
    uint32_t Align = (Sp >> 2) & 1;
    Sp = (Sp - 32) & ~(Align << 2);

    uint32_t Psr = CortexmFlags(Cpu) | Cpu->Ipsr | 1u << 24 | Align << 9 | (Cpu->It & 3) << 25 | (Cpu->It >> 2) << 10;
    uint32_t Frame[8]{Cpu->R[0], Cpu->R[1], Cpu->R[2], Cpu->R[3], Cpu->R[12], Cpu->R[14], Cpu->R[15], Psr};

    for (uint32_t i = 0; i < 8; ++i)
        BusWrite(Cpu, Sp + i * 4, Frame[i], 4);

    Cpu->R[13] = Sp;
    Cpu->R[14] = Cpu->Ipsr ? 0xFFFFFFF1 : (Cpu->Control & 2) ? 0xFFFFFFFD : 0xFFFFFFF9;
    CortexmSetMode(Cpu, Exception, Cpu->Control);
    Cpu->It                = 0;
    Cpu->Exclusive         = false;
    Cpu->Active[Exception] = 1;
    CortexmUnpend(Cpu, Exception);
    Cpu->Stall += CORTEXM_ENTRY - 1;
    Cpu->Paired = false;

    uint32_t Handler = BusRead(Cpu, Cpu->Vtor + Exception * 4, 4);
    if (!(Handler & 1)) {
        CortexmHalt(Cpu, "exception %u vector %08x is not thumb", Exception, Handler);
        return;
    }

    Cpu->R[15] = Handler & ~1u;
    CortexmFlush(Cpu, Cpu->R[15], 0);
}

static void
CortexmBranchWritePc(cortexm* Cpu, uint32_t Address)
{
    Cpu->Branched = true;
    Cpu->NextPc   = Address & ~1u;
}

static void
CortexmBxWritePc(cortexm* Cpu, uint32_t Address)
{
    if (Cpu->Ipsr && (Address >> 24) == 0xFF) {
        CortexmReturn(Cpu, Address);
        return;
    }

    if (!(Address & 1)) {
        CortexmHalt(Cpu, "branch to non thumb address %08x", Address);
        return;
    }

    Cpu->Branched = true;
    Cpu->NextPc   = Address & ~1u;
}

static void
CortexmLoadMultiple(cortexm* Cpu, uint32_t Rn, uint32_t Address, uint32_t List, bool Writeback, uint32_t Final)
{
    uint32_t Values[16];
    uint64_t Times[16];

    for (uint32_t i = 0; i < 16; ++i) {
        if ((List >> i) & 1) {
            Values[i] = CortexmLoad(Cpu, Address, 4);
            Times[i] = Cpu->Loaded;
            Address += 4;
        }
    }

    if (Writeback)
        Cpu->R[Rn] = Final;

    for (uint32_t i = 0; i < 15; ++i) {
        if ((List >> i) & 1) {
            Cpu->R[i]     = Values[i];
            Cpu->Ready[i] = Times[i];
        }
    }

    if (List >> 15) {
        Cpu->Jump = Times[15];
        CortexmBxWritePc(Cpu, Values[15]);
    }
}

static void
CortexmStoreMultiple(cortexm* Cpu, uint32_t Rn, uint32_t Address, uint32_t List, bool Writeback, uint32_t Final)
{
    for (uint32_t i = 0; i < 16; ++i) {
        if ((List >> i) & 1) {
            CortexmStore(Cpu, Address, i == 15 ? Cpu->R[15] + 4 : Cpu->R[i], 4);
            Address += 4;
        }
    }

    if (Writeback)
        Cpu->R[Rn] = Final;
}

static void
CortexmPutc(cortexm* Cpu, char Character)
{
    Cpu->Console[Cpu->ConsoleLength++ % sizeof(Cpu->Console)] = Character;

    if (Character != '\n' && Cpu->OutputLength < sizeof(Cpu->Output))
        Cpu->Output[Cpu->OutputLength++] = Character;

    if (Character == '\n' || Cpu->OutputLength == sizeof(Cpu->Output)) {
        LOG("%.*s", (int)Cpu->OutputLength, Cpu->Output);
        Cpu->OutputLength = 0;
    }
}

static void
CortexmExit(cortexm* Cpu, int Code)
{
    if (Cpu->OutputLength)
        CortexmPutc(Cpu, '\n');

    Cpu->Halted   = true;
    Cpu->ExitCode = Code;
}

static void
CortexmSemihost(cortexm* Cpu)
{
    uint32_t Argument = Cpu->R[1];

    switch (Cpu->R[0]) {
        case 0x03: {
            CortexmPutc(Cpu, (char)BusRead(Cpu, Argument, 1));
        } break;

        case 0x04: {
            for (uint32_t at = Argument; !Cpu->Halted; ++at) {
                char Character = (char)BusRead(Cpu, at, 1);
                if (!Character)
                    break;

                CortexmPutc(Cpu, Character);
            }
        } break;

        case 0x05: {
            uint32_t Data = BusRead(Cpu, Argument + 4, 4);
            uint32_t Size = BusRead(Cpu, Argument + 8, 4);

            for (uint32_t i = 0; i < Size && !Cpu->Halted; ++i)
                CortexmPutc(Cpu, (char)BusRead(Cpu, Data + i, 1));

            Cpu->R[0] = 0;
        } break;

        case 0x18: {
            CortexmExit(Cpu, Argument == 0x20026 ? 0 : 1);
        } break;

        case 0x20: {
            uint32_t Reason = BusRead(Cpu, Argument, 4);
            uint32_t Code = BusRead(Cpu, Argument + 4, 4);
            CortexmExit(Cpu, Reason == 0x20026 ? (int)Code : 1);
        } break;

        default: {
            CortexmHalt(Cpu, "unknown semihosting call %08x", Cpu->R[0]);
        } break;
    }
}

static void
CortexmWrite(cortexm* Cpu, uint32_t Rd, uint32_t Value)
{
    if (Rd == 15) {
        CortexmBranchWritePc(Cpu, Value);
    } else {
        Cpu->R[Rd] = Value;
    }
}

static void
CortexmLogicFlags(cortexm* Cpu, uint32_t Result, uint32_t Carry, bool S)
{
    if (!S)
        return;

    CortexmNz(Cpu, Result);
    Cpu->C = Carry;
}

static uint32_t
CortexmSpecialRead(cortexm* Cpu, uint32_t Sysm)
{
    switch (Sysm) {
        case 0:
        case 2: {
            return CortexmFlags(Cpu);
        } break;

        case 1:
        case 3: {
            return CortexmFlags(Cpu) | Cpu->Ipsr;
        } break;

        case 5:
        case 7: {
            return Cpu->Ipsr;
        } break;

        case 6: {
            return 0;
        } break;

        case 8: {
            return CortexmUsesPsp(Cpu) ? Cpu->OtherSp : Cpu->R[13];
        } break;

        case 9: {
            return CortexmUsesPsp(Cpu) ? Cpu->R[13] : Cpu->OtherSp;
        } break;

        case 10: {
            return Cpu->Msplim;
        } break;

        case 11: {
            return Cpu->Psplim;
        } break;

        case 16: {
            return Cpu->Primask;
        } break;

        case 17:
        case 18: {
            return Cpu->Basepri;
        } break;

        case 19: {
            return Cpu->Faultmask;
        } break;

        case 20: {
            return Cpu->Control;
        } break;

        default: {
            CortexmHalt(Cpu, "mrs of unknown special register %u", Sysm);
        } break;
    }

    return 0;
}

static void
CortexmSpecialWrite(cortexm* Cpu, uint32_t Sysm, uint32_t Mask, uint32_t Value)
{
    switch (Sysm) {
        case 0:
        case 1:
        case 2:
        case 3: {
            if (Mask & 2)
                CortexmSetFlags(Cpu, (Value & 0xF8000000) | (Cpu->Ge << 16));

            if (Mask & 1)
                Cpu->Ge = (Value >> 16) & 15;
        } break;

        case 8: {
            if (CortexmUsesPsp(Cpu)) {
                Cpu->OtherSp = Value & ~3u;
            } else {
                Cpu->R[13] = Value & ~3u;
            }
        } break;

        case 9: {
            if (CortexmUsesPsp(Cpu)) {
                Cpu->R[13] = Value & ~3u;
            } else {
                Cpu->OtherSp = Value & ~3u;
            }
        } break;

        case 10: {
            Cpu->Msplim = Value & ~7u;
        } break;

        case 11: {
            Cpu->Psplim = Value & ~7u;
        } break;

        case 16: {
            Cpu->Primask = Value & 1;
        } break;

        case 17: {
            Cpu->Basepri = Value & 0xF0;
        } break;

        case 18: {
            if ((Value & 0xF0) && (!Cpu->Basepri || (Value & 0xF0) < Cpu->Basepri))
                Cpu->Basepri = Value & 0xF0;
        } break;

        case 19: {
            Cpu->Faultmask = Value & 1;
        } break;

        case 20: {
            uint32_t Control = Value & 7;
            if (Cpu->Ipsr)
                Control = (Control & ~2u) | (Cpu->Control & 2);

            CortexmSetMode(Cpu, Cpu->Ipsr, Control);
        } break;

        default: {
            CortexmHalt(Cpu, "msr of unknown special register %u", Sysm);
        } break;
    }
}

static void
CortexmReset(cortexm* Cpu, uint32_t Vtor)
{
    for (uint32_t i = 0; i < CORTEXM_EXCEPTIONS; ++i)
        CortexmUnpend(Cpu, i);

    Cpu->Vtor  = Vtor;
    Cpu->Ccr   = 0x201;
    Cpu->R[13] = BusRead(Cpu, Vtor, 4) & ~3u;
    Cpu->R[14] = 0xFFFFFFFF;

    uint32_t Entry = BusRead(Cpu, Vtor + 4, 4);
    if (!(Entry & 1))
        CortexmHalt(Cpu, "reset vector %08x is not thumb", Entry);

    Cpu->R[15] = Entry & ~1u;
    CortexmFlush(Cpu, Cpu->R[15], 0);
}

static int32_t
CortexmHalf(uint32_t Value, bool Top)
{
    return (int16_t)(Top ? Value >> 16 : Value);
}
