static void
CortexmAnd(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, uint32_t Carry, bool S)
{
    uint32_t Result = N & Operand;
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

static void
CortexmTst(cortexm* Cpu, uint32_t N, uint32_t Operand, uint32_t Carry)
{
    CortexmLogicFlags(Cpu, N & Operand, Carry, true);
}

static void
CortexmBic(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, uint32_t Carry, bool S)
{
    uint32_t Result = N & ~Operand;
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

static void
CortexmOrr(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, uint32_t Carry, bool S)
{
    uint32_t Result = N | Operand;
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

static void
CortexmOrn(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, uint32_t Carry, bool S)
{
    uint32_t Result = N | ~Operand;
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

static void
CortexmEor(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, uint32_t Carry, bool S)
{
    uint32_t Result = N ^ Operand;
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

static void
CortexmTeq(cortexm* Cpu, uint32_t N, uint32_t Operand, uint32_t Carry)
{
    CortexmLogicFlags(Cpu, N ^ Operand, Carry, true);
}

static void
CortexmMov(cortexm* Cpu, uint32_t Rd, uint32_t Operand, uint32_t Carry, bool S)
{
    CortexmWrite(Cpu, Rd, Operand);
    CortexmLogicFlags(Cpu, Operand, Carry, S);
}

static void
CortexmMvn(cortexm* Cpu, uint32_t Rd, uint32_t Operand, uint32_t Carry, bool S)
{
    CortexmWrite(Cpu, Rd, ~Operand);
    CortexmLogicFlags(Cpu, ~Operand, Carry, S);
}

static void
CortexmLsl(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t Amount, bool S)
{
    uint32_t Carry = 0;
    uint32_t Result = CortexmShift(M, CORTEXM_LSL, Amount, Cpu->C, &Carry);
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

static void
CortexmLsr(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t Amount, bool S)
{
    uint32_t Carry = 0;
    uint32_t Result = CortexmShift(M, CORTEXM_LSR, Amount, Cpu->C, &Carry);
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

static void
CortexmAsr(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t Amount, bool S)
{
    uint32_t Carry = 0;
    uint32_t Result = CortexmShift(M, CORTEXM_ASR, Amount, Cpu->C, &Carry);
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

static void
CortexmRor(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t Amount, bool S)
{
    uint32_t Carry = 0;
    uint32_t Result = CortexmShift(M, CORTEXM_ROR, Amount, Cpu->C, &Carry);
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

static void
CortexmRrx(cortexm* Cpu, uint32_t Rd, uint32_t M, bool S)
{
    uint32_t Carry = 0;
    uint32_t Result = CortexmShift(M, CORTEXM_RRX, 1, Cpu->C, &Carry);
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

static void
CortexmAdd(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, bool S)
{
    CortexmWrite(Cpu, Rd, CortexmAddWithCarry(Cpu, N, Operand, 0, S));
}

static void
CortexmCmn(cortexm* Cpu, uint32_t N, uint32_t Operand)
{
    CortexmAddWithCarry(Cpu, N, Operand, 0, true);
}

static void
CortexmAdc(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, bool S)
{
    CortexmWrite(Cpu, Rd, CortexmAddWithCarry(Cpu, N, Operand, Cpu->C, S));
}

static void
CortexmSbc(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, bool S)
{
    CortexmWrite(Cpu, Rd, CortexmAddWithCarry(Cpu, N, ~Operand, Cpu->C, S));
}

static void
CortexmSub(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, bool S)
{
    CortexmWrite(Cpu, Rd, CortexmAddWithCarry(Cpu, N, ~Operand, 1, S));
}

static void
CortexmCmp(cortexm* Cpu, uint32_t N, uint32_t Operand)
{
    CortexmAddWithCarry(Cpu, N, ~Operand, 1, true);
}

static void
CortexmRsb(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, bool S)
{
    CortexmWrite(Cpu, Rd, CortexmAddWithCarry(Cpu, ~N, Operand, 1, S));
}

static void
CortexmMul(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M, bool S)
{
    uint32_t Result = N * M;
    Cpu->R[Rd] = Result;
    Cpu->At   += 1;

    if (S)
        CortexmNz(Cpu, Result);
}

static void
CortexmAdr(cortexm* Cpu, uint32_t Rd, uint32_t Imm, bool Add)
{
    uint32_t Base = CortexmLiteralBase(Cpu);
    Cpu->R[Rd] = Add ? Base + Imm : Base - Imm;
}

static void
CortexmMovt(cortexm* Cpu, uint32_t Rd, uint32_t Imm16)
{
    Cpu->R[Rd] = (Cpu->R[Rd] & 0xFFFF) | Imm16 << 16;
}

static void
CortexmSsat(cortexm* Cpu, uint32_t Rd, int64_t Operand, uint32_t Bits)
{
    Cpu->R[Rd] = CortexmSaturate(Cpu, Operand, Bits, false);
}

static void
CortexmUsat(cortexm* Cpu, uint32_t Rd, int64_t Operand, uint32_t Bits)
{
    Cpu->R[Rd] = CortexmSaturate(Cpu, Operand, Bits, true);
}

static void
CortexmSbfx(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Lsb, uint32_t Width)
{
    Cpu->R[Rd] = (uint32_t)((int32_t)(N << (32 - Lsb - Width)) >> (32 - Width));
}

static void
CortexmUbfx(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Lsb, uint32_t Width)
{
    uint32_t Mask = Width == 32 ? 0xFFFFFFFF : (1u << Width) - 1;
    Cpu->R[Rd] = (N >> Lsb) & Mask;
}

static void
CortexmBfi(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Lsb, uint32_t Msb)
{
    uint32_t Width = Msb - Lsb + 1;
    uint32_t Mask = (Width == 32 ? 0xFFFFFFFF : (1u << Width) - 1) << Lsb;
    Cpu->R[Rd] = (Cpu->R[Rd] & ~Mask) | ((N << Lsb) & Mask);
}

static void
CortexmBfc(cortexm* Cpu, uint32_t Rd, uint32_t Lsb, uint32_t Msb)
{
    CortexmBfi(Cpu, Rd, 0, Lsb, Msb);
}

static void
CortexmPkh(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, bool Top)
{
    if (Top) {
        Cpu->R[Rd] = (N & 0xFFFF0000) | (Operand & 0xFFFF);
    } else {
        Cpu->R[Rd] = (Operand & 0xFFFF0000) | (N & 0xFFFF);
    }
}

static void
CortexmSxth(cortexm* Cpu, uint32_t Rd, uint32_t Add, uint32_t Rotated)
{
    Cpu->R[Rd] = Add + CortexmSignExtend(Rotated, 16);
}

static void
CortexmUxth(cortexm* Cpu, uint32_t Rd, uint32_t Add, uint32_t Rotated)
{
    Cpu->R[Rd] = Add + (Rotated & 0xFFFF);
}

static void
CortexmSxtb(cortexm* Cpu, uint32_t Rd, uint32_t Add, uint32_t Rotated)
{
    Cpu->R[Rd] = Add + CortexmSignExtend(Rotated, 8);
}

static void
CortexmUxtb(cortexm* Cpu, uint32_t Rd, uint32_t Add, uint32_t Rotated)
{
    Cpu->R[Rd] = Add + (Rotated & 0xFF);
}

static void
CortexmSxtb16(cortexm* Cpu, uint32_t Rd, uint32_t Add, uint32_t Rotated)
{
    uint32_t Low = (CortexmSignExtend(Rotated & 0xFF, 8) + Add) & 0xFFFF;
    uint32_t High = CortexmSignExtend((Rotated >> 16) & 0xFF, 8) + (Add >> 16);
    Cpu->R[Rd] = High << 16 | Low;
}

static void
CortexmUxtb16(cortexm* Cpu, uint32_t Rd, uint32_t Add, uint32_t Rotated)
{
    uint32_t Low = ((Rotated & 0xFF) + Add) & 0xFFFF;
    uint32_t High = ((Rotated >> 16) & 0xFF) + (Add >> 16);
    Cpu->R[Rd] = High << 16 | Low;
}

static void
CortexmRev(cortexm* Cpu, uint32_t Rd, uint32_t M)
{
    Cpu->R[Rd] = ByteSwap32(M);
}

static void
CortexmRev16(cortexm* Cpu, uint32_t Rd, uint32_t M)
{
    Cpu->R[Rd] = (M & 0xFF00FF00) >> 8 | (M & 0x00FF00FF) << 8;
}

static void
CortexmRevsh(cortexm* Cpu, uint32_t Rd, uint32_t M)
{
    Cpu->R[Rd] = CortexmSignExtend((M & 0xFF) << 8 | ((M >> 8) & 0xFF), 16);
}

static void
CortexmRbit(cortexm* Cpu, uint32_t Rd, uint32_t M)
{
    uint32_t Result = 0;

    for (uint32_t i = 0; i < 32; ++i)
        Result |= ((M >> i) & 1) << (31 - i);

    Cpu->R[Rd] = Result;
}

static void
CortexmClz(cortexm* Cpu, uint32_t Rd, uint32_t M)
{
    Cpu->R[Rd] = M ? 31 - BitScanReverse32(M) : 32;
}

static void
CortexmQadd(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t N)
{
    Cpu->R[Rd] = CortexmSaturate(Cpu, (int64_t)(int32_t)M + (int32_t)N, 32, false);
}

static void
CortexmQdadd(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t N)
{
    int32_t Doubled = (int32_t)CortexmSaturate(Cpu, (int64_t)(int32_t)N * 2, 32, false);
    Cpu->R[Rd] = CortexmSaturate(Cpu, (int64_t)(int32_t)M + Doubled, 32, false);
}

static void
CortexmQsub(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t N)
{
    Cpu->R[Rd] = CortexmSaturate(Cpu, (int64_t)(int32_t)M - (int32_t)N, 32, false);
}

static void
CortexmQdsub(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t N)
{
    int32_t Doubled = (int32_t)CortexmSaturate(Cpu, (int64_t)(int32_t)N * 2, 32, false);
    Cpu->R[Rd] = CortexmSaturate(Cpu, (int64_t)(int32_t)M - Doubled, 32, false);
}

static void
CortexmMla(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M, uint32_t A)
{
    CortexmProduct(Cpu, Rd, N * M + A);
}

static void
CortexmMls(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M, uint32_t A)
{
    CortexmProduct(Cpu, Rd, A - N * M);
}

static void
CortexmSmla(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M, uint32_t A, bool NTop, bool MTop)
{
    int64_t Result = (int64_t)CortexmHalf(N, NTop) * CortexmHalf(M, MTop) + (int32_t)A;
    if (Result != (int32_t)Result)
        Cpu->Q = 1;

    CortexmProduct(Cpu, Rd, (uint32_t)Result);
}

static void
CortexmSmlaw(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M, uint32_t A, bool MTop)
{
    int64_t Result = (((int64_t)(int32_t)N * CortexmHalf(M, MTop)) >> 16) + (int32_t)A;
    if (Result != (int32_t)Result)
        Cpu->Q = 1;

    CortexmProduct(Cpu, Rd, (uint32_t)Result);
}

static void
CortexmSmmla(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M, uint32_t A, bool Round)
{
    int64_t Result = ((int64_t)A << 32) + (int64_t)(int32_t)N * (int32_t)M;
    if (Round)
        Result += 0x80000000;

    CortexmProduct(Cpu, Rd, (uint32_t)((uint64_t)Result >> 32));
}

static void
CortexmSmmls(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M, uint32_t A, bool Round)
{
    int64_t Result = ((int64_t)A << 32) - (int64_t)(int32_t)N * (int32_t)M;
    if (Round)
        Result += 0x80000000;

    CortexmProduct(Cpu, Rd, (uint32_t)((uint64_t)Result >> 32));
}

static void
CortexmSmull(cortexm* Cpu, uint32_t Lo, uint32_t Hi, uint32_t N, uint32_t M)
{
    uint64_t Result = (uint64_t)((int64_t)(int32_t)N * (int32_t)M);
    CortexmProduct(Cpu, Lo, (uint32_t)Result);
    CortexmProduct(Cpu, Hi, (uint32_t)(Result >> 32));
}

static void
CortexmUmull(cortexm* Cpu, uint32_t Lo, uint32_t Hi, uint32_t N, uint32_t M)
{
    uint64_t Result = (uint64_t)N * M;
    CortexmProduct(Cpu, Lo, (uint32_t)Result);
    CortexmProduct(Cpu, Hi, (uint32_t)(Result >> 32));
}

static void
CortexmSmlal(cortexm* Cpu, uint32_t Lo, uint32_t Hi, uint32_t N, uint32_t M)
{
    uint64_t Accumulate = (uint64_t)Cpu->R[Hi] << 32 | Cpu->R[Lo];
    uint64_t Result = Accumulate + (uint64_t)((int64_t)(int32_t)N * (int32_t)M);
    CortexmProduct(Cpu, Lo, (uint32_t)Result);
    CortexmProduct(Cpu, Hi, (uint32_t)(Result >> 32));
}

static void
CortexmUmlal(cortexm* Cpu, uint32_t Lo, uint32_t Hi, uint32_t N, uint32_t M)
{
    uint64_t Accumulate = (uint64_t)Cpu->R[Hi] << 32 | Cpu->R[Lo];
    uint64_t Result = Accumulate + (uint64_t)N * M;
    CortexmProduct(Cpu, Lo, (uint32_t)Result);
    CortexmProduct(Cpu, Hi, (uint32_t)(Result >> 32));
}

static void
CortexmUmaal(cortexm* Cpu, uint32_t Lo, uint32_t Hi, uint32_t N, uint32_t M)
{
    uint64_t Result = (uint64_t)N * M + Cpu->R[Lo] + Cpu->R[Hi];
    CortexmProduct(Cpu, Lo, (uint32_t)Result);
    CortexmProduct(Cpu, Hi, (uint32_t)(Result >> 32));
}

static void
CortexmSdiv(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M)
{
    int32_t A = (int32_t)N;
    int32_t B = (int32_t)M;
    uint32_t AbsA = A < 0 ? 0u - (uint32_t)A : (uint32_t)A;
    uint32_t AbsB = B < 0 ? 0u - (uint32_t)B : (uint32_t)B;
    Cpu->At   += CortexmDivideCycles(AbsA, AbsB) - 1;
    Cpu->R[Rd] = !B ? 0 : (A == INT32_MIN && B == -1) ? (uint32_t)A : (uint32_t)(A / B);
}

static void
CortexmUdiv(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M)
{
    Cpu->At   += CortexmDivideCycles(N, M) - 1;
    Cpu->R[Rd] = M ? N / M : 0;
}

static void
CortexmB(cortexm* Cpu, uint32_t Offset)
{
    CortexmBranchWritePc(Cpu, Cpu->R[15] + 4 + Offset);
}

static void
CortexmBl(cortexm* Cpu, uint32_t Offset)
{
    Cpu->R[14] = Cpu->NextPc | 1;
    CortexmBranchWritePc(Cpu, Cpu->R[15] + 4 + Offset);
}

static void
CortexmBx(cortexm* Cpu, uint32_t M)
{
    CortexmBxWritePc(Cpu, M);
}

static void
CortexmBlx(cortexm* Cpu, uint32_t M)
{
    Cpu->R[14] = Cpu->NextPc | 1;
    CortexmBxWritePc(Cpu, M);
}

static void
CortexmCbz(cortexm* Cpu, uint32_t N, uint32_t Offset, bool NonZero)
{
    if ((N != 0) == NonZero)
        CortexmBranchWritePc(Cpu, Cpu->R[15] + 4 + Offset);
}

static void
CortexmTbb(cortexm* Cpu, uint32_t Base, uint32_t Index, bool Half)
{
    uint32_t Offset = Half ? CortexmLoad(Cpu, Base + Index * 2, 2) : CortexmLoad(Cpu, Base + Index, 1);
    CortexmBranchWritePc(Cpu, Cpu->R[15] + 4 + Offset * 2);
}

static void
CortexmIt(cortexm* Cpu, uint32_t FirstMask)
{
    Cpu->It = FirstMask;
}

static void
CortexmLdr(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    uint32_t Value = CortexmLoad(Cpu, Address, 4);

    if (Rt == 15) {
        Cpu->Jump = Cpu->Loaded;
        CortexmBxWritePc(Cpu, Value);
    } else {
        CortexmSetLoaded(Cpu, Rt, Value);
    }
}

static void
CortexmLdrh(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    CortexmSetLoaded(Cpu, Rt, CortexmLoad(Cpu, Address, 2));
}

static void
CortexmLdrsh(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    CortexmSetLoaded(Cpu, Rt, CortexmSignExtend(CortexmLoad(Cpu, Address, 2), 16));
}

static void
CortexmLdrb(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    CortexmSetLoaded(Cpu, Rt, CortexmLoad(Cpu, Address, 1));
}

static void
CortexmLdrsb(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    CortexmSetLoaded(Cpu, Rt, CortexmSignExtend(CortexmLoad(Cpu, Address, 1), 8));
}

static void
CortexmStr(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    CortexmStore(Cpu, Address, Cpu->R[Rt], 4);
}

static void
CortexmStrh(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    CortexmStore(Cpu, Address, Cpu->R[Rt], 2);
}

static void
CortexmStrb(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    CortexmStore(Cpu, Address, Cpu->R[Rt], 1);
}

static void
CortexmLdrd(cortexm* Cpu, uint32_t Rt, uint32_t Rt2, uint32_t Address)
{
    uint32_t First = CortexmLoad(Cpu, Address, 4);
    uint64_t Loaded = Cpu->Loaded;
    uint32_t Second = CortexmLoad(Cpu, Address + 4, 4);
    CortexmSetLoaded(Cpu, Rt2, Second);
    Cpu->Loaded = Loaded;
    CortexmSetLoaded(Cpu, Rt, First);
}

static void
CortexmStrd(cortexm* Cpu, uint32_t Rt, uint32_t Rt2, uint32_t Address)
{
    CortexmStore(Cpu, Address, Cpu->R[Rt], 4);
    CortexmStore(Cpu, Address + 4, Cpu->R[Rt2], 4);
}

static void
CortexmLdm(cortexm* Cpu, uint32_t Rn, uint32_t List, bool Writeback)
{
    uint32_t Address = CortexmReg(Cpu, Rn);
    bool Write = Writeback && !((List >> Rn) & 1);
    CortexmLoadMultiple(Cpu, Rn, Address, List, Write, Address + 4 * CortexmCount(List));
}

static void
CortexmLdmdb(cortexm* Cpu, uint32_t Rn, uint32_t List, bool Writeback)
{
    uint32_t Address = CortexmReg(Cpu, Rn) - 4 * CortexmCount(List);
    CortexmLoadMultiple(Cpu, Rn, Address, List, Writeback && !((List >> Rn) & 1), Address);
}

static void
CortexmStm(cortexm* Cpu, uint32_t Rn, uint32_t List, bool Writeback)
{
    uint32_t Address = CortexmReg(Cpu, Rn);
    CortexmStoreMultiple(Cpu, Rn, Address, List, Writeback, Address + 4 * CortexmCount(List));
}

static void
CortexmStmdb(cortexm* Cpu, uint32_t Rn, uint32_t List, bool Writeback)
{
    uint32_t Address = CortexmReg(Cpu, Rn) - 4 * CortexmCount(List);
    CortexmStoreMultiple(Cpu, Rn, Address, List, Writeback, Address);
}

static void
CortexmPush(cortexm* Cpu, uint32_t List)
{
    CortexmStmdb(Cpu, 13, List, true);
}

static void
CortexmPop(cortexm* Cpu, uint32_t List)
{
    CortexmLdm(Cpu, 13, List, true);
}

static void
CortexmLdrex(cortexm* Cpu, uint32_t Rt, uint32_t Address, uint32_t Size)
{
    CortexmSetLoaded(Cpu, Rt, CortexmLoad(Cpu, Address, Size));
    Cpu->Exclusive = true;
}

static void
CortexmStrex(cortexm* Cpu, uint32_t Rd, uint32_t Rt, uint32_t Address, uint32_t Size)
{
    if (Cpu->Exclusive)
        CortexmStore(Cpu, Address, Cpu->R[Rt], Size);

    Cpu->R[Rd]     = !Cpu->Exclusive;
    Cpu->Exclusive = false;
}

static void
CortexmLda(cortexm* Cpu, uint32_t Rt, uint32_t Address, uint32_t Size)
{
    CortexmSetLoaded(Cpu, Rt, CortexmLoad(Cpu, Address, Size));
}

static void
CortexmStl(cortexm* Cpu, uint32_t Rt, uint32_t Address, uint32_t Size)
{
    CortexmStore(Cpu, Address, Cpu->R[Rt], Size);
}

static void
CortexmClrex(cortexm* Cpu)
{
    Cpu->Exclusive = false;
}

static void
CortexmDmb(cortexm* Cpu)
{
}

static void
CortexmDsb(cortexm* Cpu)
{
}

static void
CortexmIsb(cortexm* Cpu)
{
    CortexmFlush(Cpu, Cpu->NextPc, 0);
}

static void
CortexmMrs(cortexm* Cpu, uint32_t Rd, uint32_t Sysm)
{
    Cpu->R[Rd] = CortexmSpecialRead(Cpu, Sysm);
}

static void
CortexmMsr(cortexm* Cpu, uint32_t Sysm, uint32_t Mask, uint32_t N)
{
    CortexmSpecialWrite(Cpu, Sysm, Mask, N);
}

static void
CortexmCps(cortexm* Cpu, uint32_t Disable, bool I, bool F)
{
    if (I)
        Cpu->Primask = Disable;

    if (F)
        Cpu->Faultmask = Disable;
}

static void
CortexmBkpt(cortexm* Cpu, uint32_t Imm8)
{
    if (Imm8 == 0xAB) {
        CortexmSemihost(Cpu);
    } else {
        CortexmHalt(Cpu, "breakpoint %02x", Imm8);
    }
}

static void
CortexmUdf(cortexm* Cpu, uint32_t Imm)
{
    CortexmHalt(Cpu, "udf %x", Imm);
}

static void
CortexmSvc(cortexm* Cpu, uint32_t Imm8)
{
    int32_t Priority = CortexmExceptionPriority(Cpu, CORTEXM_SVCALL);
    int32_t Current = CortexmExecutionPriority(Cpu, true);

    if (Priority >= Current) {
        CortexmHalt(Cpu, "svc %02x escalates to hardfault", Imm8);
        return;
    }

    CortexmPend(Cpu, CORTEXM_SVCALL);
}

static void
CortexmNop(cortexm* Cpu)
{
}

static void
CortexmYield(cortexm* Cpu)
{
}

static void
CortexmWfe(cortexm* Cpu)
{
}

static void
CortexmWfi(cortexm* Cpu)
{
    Cpu->Sleeping = true;
}

static void
CortexmSev(cortexm* Cpu)
{
}
