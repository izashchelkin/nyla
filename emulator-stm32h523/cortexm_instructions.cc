// AND (immediate, register)
// Bitwise AND performs a bitwise AND of a register value and an immediate value or an
// optionally-shifted register value, and writes the result to the destination register.
// It can optionally update the condition flags based on the result.
//   imm T1  1111 0i00 000S nnnn 0iii dddd iiii iiii
//   reg T1  0100 0000 00mm mddd
//   reg T2  1110 1010 000S nnnn 0iii dddd iitt mmmm
// Rd = Rn & operand
// Flags if S: N, Z from result; C = carry out of the immediate expansion or shift; V unchanged.
static void
CortexmAnd(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, uint32_t Carry, bool S)
{
    uint32_t Result = N & Operand;
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

// TST (immediate, register)
// Test performs a bitwise AND operation on a register value and an immediate value or an
// optionally-shifted register value. It updates the condition flags based on the result, and
// discards the result.
//   imm T1  1111 0i00 0001 nnnn 0iii 1111 iiii iiii
//   reg T1  0100 0010 00mm mnnn
//   reg T2  1110 1010 0001 nnnn 0iii 1111 iitt mmmm
// Flags: N, Z from Rn & operand; C = carry out of the immediate expansion or shift; V unchanged.
static void
CortexmTst(cortexm* Cpu, uint32_t N, uint32_t Operand, uint32_t Carry)
{
    CortexmLogicFlags(Cpu, N & Operand, Carry, true);
}

// BIC (immediate, register)
// Bitwise Bit Clear performs a bitwise AND of a register value and the complement of an
// immediate value or an optionally-shifted register value, and writes the result to the
// destination register. It can optionally update the condition flags based on the result.
//   imm T1  1111 0i00 001S nnnn 0iii dddd iiii iiii
//   reg T1  0100 0011 10mm mddd
//   reg T2  1110 1010 001S nnnn 0iii dddd iitt mmmm
// Rd = Rn & ~operand
// Flags if S: N, Z from result; C = carry out of the immediate expansion or shift; V unchanged.
static void
CortexmBic(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, uint32_t Carry, bool S)
{
    uint32_t Result = N & ~Operand;
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

// ORR (immediate, register)
// Bitwise OR performs a bitwise (inclusive) OR of a register value and an immediate value or an
// optionally-shifted register value, and writes the result to the destination register. It can
// optionally update the condition flags based on the result.
//   imm T1  1111 0i00 010S nnnn 0iii dddd iiii iiii   (nnnn != 1111)
//   reg T1  0100 0011 00mm mddd
//   reg T2  1110 1010 010S nnnn 0iii dddd iitt mmmm   (nnnn != 1111)
// Rd = Rn | operand
// Flags if S: N, Z from result; C = carry out of the immediate expansion or shift; V unchanged.
static void
CortexmOrr(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, uint32_t Carry, bool S)
{
    uint32_t Result = N | Operand;
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

// ORN (immediate, register)
// Bitwise OR NOT performs a bitwise (inclusive) OR of a register value and the complement of an
// immediate value or an optionally-shifted register value, and writes the result to the
// destination register. It can optionally update the condition flags based on the result.
//   imm T1  1111 0i00 011S nnnn 0iii dddd iiii iiii   (nnnn != 1111)
//   reg T1  1110 1010 011S nnnn 0iii dddd iitt mmmm   (nnnn != 1111)
// Rd = Rn | ~operand
// Flags if S: N, Z from result; C = carry out of the immediate expansion or shift; V unchanged.
static void
CortexmOrn(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, uint32_t Carry, bool S)
{
    uint32_t Result = N | ~Operand;
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

// EOR (immediate, register)
// Bitwise Exclusive OR performs a bitwise exclusive OR of a register value and an immediate
// value or an optionally-shifted register value, and writes the result to the destination
// register. It can optionally update the condition flags based on the result.
//   imm T1  1111 0i00 100S nnnn 0iii dddd iiii iiii
//   reg T1  0100 0000 01mm mddd
//   reg T2  1110 1010 100S nnnn 0iii dddd iitt mmmm
// Rd = Rn ^ operand
// Flags if S: N, Z from result; C = carry out of the immediate expansion or shift; V unchanged.
static void
CortexmEor(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, uint32_t Carry, bool S)
{
    uint32_t Result = N ^ Operand;
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

// TEQ (immediate, register)
// Test Equivalence performs a bitwise exclusive OR operation on a register value and an
// immediate value or an optionally-shifted register value. It updates the condition flags based
// on the result, and discards the result.
//   imm T1  1111 0i00 1001 nnnn 0iii 1111 iiii iiii
//   reg T1  1110 1010 1001 nnnn 0iii 1111 iitt mmmm
// Flags: N, Z from Rn ^ operand; C = carry out of the immediate expansion or shift; V unchanged.
static void
CortexmTeq(cortexm* Cpu, uint32_t N, uint32_t Operand, uint32_t Carry)
{
    CortexmLogicFlags(Cpu, N ^ Operand, Carry, true);
}

// MOV (immediate, register)
// Move writes an immediate value or the value of a register to the destination register. It can
// optionally update the condition flags based on the value. A 32-bit MOV (register) with a
// nonzero shift is the LSL, LSR, ASR, ROR or RRX (immediate) instruction.
//   imm T1  0010 0ddd iiii iiii                       MOVS, flags unless in IT block
//   imm T2  1111 0i00 010S 1111 0iii dddd iiii iiii
//   imm T3  1111 0i10 0100 iiii 0iii dddd iiii iiii   MOVW, imm16 = imm4:i:imm3:imm8
//   reg T1  0100 0110 dmmm mddd                       Rd = 15 branches
//   reg T2  0000 0000 00mm mddd                       MOVS, same encoding as LSLS #0
//   reg T3  1110 1010 010S 1111 0iii dddd iitt mmmm
// Rd = operand
// Flags if S: N, Z from result; C = carry out of the immediate expansion or shift; V unchanged.
static void
CortexmMov(cortexm* Cpu, uint32_t Rd, uint32_t Operand, uint32_t Carry, bool S)
{
    CortexmWrite(Cpu, Rd, Operand);
    CortexmLogicFlags(Cpu, Operand, Carry, S);
}

// MVN (immediate, register)
// Bitwise NOT writes the bitwise inverse of an immediate value or an optionally-shifted register
// value to the destination register. It can optionally update the condition flags based on the
// result.
//   imm T1  1111 0i00 011S 1111 0iii dddd iiii iiii
//   reg T1  0100 0011 11mm mddd
//   reg T2  1110 1010 011S 1111 0iii dddd iitt mmmm
// Rd = ~operand
// Flags if S: N, Z from result; C = carry out of the immediate expansion or shift; V unchanged.
static void
CortexmMvn(cortexm* Cpu, uint32_t Rd, uint32_t Operand, uint32_t Carry, bool S)
{
    CortexmWrite(Cpu, Rd, ~Operand);
    CortexmLogicFlags(Cpu, ~Operand, Carry, S);
}

// LSL (immediate, register)
// Logical Shift Left shifts a register value left by an immediate number of bits or by a variable
// number of bits read from the bottom byte of a register, shifting in zeros, and writes the
// result to the destination register. It can optionally update the condition flags.
//   imm T1  0000 0iii iimm mddd                       imm5 != 0
//   imm T2  1110 1010 010S 1111 0iii dddd ii00 mmmm
//   reg T1  0100 0000 10mm mddd                       Rdn = Rdn << Rm<7:0>
//   reg T2  1111 1010 000S nnnn 1111 dddd 0000 mmmm
// Rd = Rm << amount
// Flags if S: N, Z from result; C = last bit shifted out, unchanged for amount 0; V unchanged.
static void
CortexmLsl(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t Amount, bool S)
{
    uint32_t Carry = 0;
    uint32_t Result = CortexmShift(M, CORTEXM_LSL, Amount, Cpu->C, &Carry);
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

// LSR (immediate, register)
// Logical Shift Right shifts a register value right by an immediate number of bits or by a
// variable number of bits read from the bottom byte of a register, shifting in zeros, and writes
// the result to the destination register. It can optionally update the condition flags.
//   imm T1  0000 1iii iimm mddd                       imm5 = 0 shifts by 32
//   imm T2  1110 1010 010S 1111 0iii dddd ii01 mmmm
//   reg T1  0100 0000 11mm mddd
//   reg T2  1111 1010 001S nnnn 1111 dddd 0000 mmmm
// Rd = Rm >> amount
// Flags if S: N, Z from result; C = last bit shifted out, unchanged for amount 0; V unchanged.
static void
CortexmLsr(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t Amount, bool S)
{
    uint32_t Carry = 0;
    uint32_t Result = CortexmShift(M, CORTEXM_LSR, Amount, Cpu->C, &Carry);
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

// ASR (immediate, register)
// Arithmetic Shift Right shifts a register value right by an immediate number of bits or by a
// variable number of bits read from the bottom byte of a register, shifting in copies of its
// sign bit, and writes the result to the destination register. It can optionally update the
// condition flags.
//   imm T1  0001 0iii iimm mddd                       imm5 = 0 shifts by 32
//   imm T2  1110 1010 010S 1111 0iii dddd ii10 mmmm
//   reg T1  0100 0001 00mm mddd
//   reg T2  1111 1010 010S nnnn 1111 dddd 0000 mmmm
// Rd = (int32_t)Rm >> amount
// Flags if S: N, Z from result; C = last bit shifted out, unchanged for amount 0; V unchanged.
static void
CortexmAsr(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t Amount, bool S)
{
    uint32_t Carry = 0;
    uint32_t Result = CortexmShift(M, CORTEXM_ASR, Amount, Cpu->C, &Carry);
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

// ROR (immediate, register)
// Rotate Right provides the value of the contents of a register rotated by a constant value or
// by a variable number of bits read from the bottom byte of a register. The bits that are
// rotated off the right end are inserted into the vacated bit positions on the left. It can
// optionally update the condition flags.
//   imm T1  1110 1010 010S 1111 0iii dddd ii11 mmmm   imm5 != 0
//   reg T1  0100 0001 11mm mddd
//   reg T2  1111 1010 011S nnnn 1111 dddd 0000 mmmm
// Rd = Rm rotated right by amount % 32
// Flags if S: N, Z from result; C = result<31>, unchanged for amount 0; V unchanged.
static void
CortexmRor(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t Amount, bool S)
{
    uint32_t Carry = 0;
    uint32_t Result = CortexmShift(M, CORTEXM_ROR, Amount, Cpu->C, &Carry);
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

// RRX
// Rotate Right with Extend provides the value of the contents of a register shifted right by one
// place, with the Carry flag shifted into bit[31]. It can optionally update the condition flags.
//   T1  1110 1010 010S 1111 0000 dddd 0011 mmmm
// Rd = C:Rm<31:1>
// Flags if S: N, Z from result; C = Rm<0>; V unchanged.
static void
CortexmRrx(cortexm* Cpu, uint32_t Rd, uint32_t M, bool S)
{
    uint32_t Carry = 0;
    uint32_t Result = CortexmShift(M, CORTEXM_RRX, 1, Cpu->C, &Carry);
    CortexmWrite(Cpu, Rd, Result);
    CortexmLogicFlags(Cpu, Result, Carry, S);
}

// ADD (immediate, register, SP plus immediate, SP plus register)
// Add adds an immediate value or an optionally-shifted register value to a register value, and
// writes the result to the destination register. It can optionally update the condition flags
// based on the result.
//   imm T1  0001 110i iinn nddd                       ADDS Rd, Rn, #imm3
//   imm T2  0011 0ddd iiii iiii                       ADDS Rdn, #imm8
//   imm T3  1111 0i01 000S nnnn 0iii dddd iiii iiii
//   imm T4  1111 0i10 0000 nnnn 0iii dddd iiii iiii   ADDW, imm12, never sets flags
//   reg T1  0001 100m mmnn nddd
//   reg T2  0100 0100 dmmm mddd                       high registers, Rd = 15 branches
//   reg T3  1110 1011 000S nnnn 0iii dddd iitt mmmm
//   sp  T1  1010 1ddd iiii iiii                       Rd = SP + imm8 * 4
//   sp  T2  1011 0000 0iii iiii                       SP = SP + imm7 * 4
// Rd = Rn + operand
// Flags if S: N, Z from result; C = unsigned carry out; V = signed overflow.
static void
CortexmAdd(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, bool S)
{
    CortexmWrite(Cpu, Rd, CortexmAddWithCarry(Cpu, N, Operand, 0, S));
}

// CMN (immediate, register)
// Compare Negative adds a register value and an immediate value or an optionally-shifted register
// value. It updates the condition flags based on the result, and discards the result.
//   imm T1  1111 0i01 0001 nnnn 0iii 1111 iiii iiii
//   reg T1  0100 0010 11mm mnnn
//   reg T2  1110 1011 0001 nnnn 0iii 1111 iitt mmmm
// Flags: N, Z, C, V from Rn + operand.
static void
CortexmCmn(cortexm* Cpu, uint32_t N, uint32_t Operand)
{
    CortexmAddWithCarry(Cpu, N, Operand, 0, true);
}

// ADC (immediate, register)
// Add with Carry adds an immediate value or an optionally-shifted register value and the Carry
// flag value to a register value, and writes the result to the destination register. It can
// optionally update the condition flags based on the result.
//   imm T1  1111 0i01 010S nnnn 0iii dddd iiii iiii
//   reg T1  0100 0001 01mm mddd
//   reg T2  1110 1011 010S nnnn 0iii dddd iitt mmmm
// Rd = Rn + operand + C
// Flags if S: N, Z from result; C = unsigned carry out; V = signed overflow.
static void
CortexmAdc(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, bool S)
{
    CortexmWrite(Cpu, Rd, CortexmAddWithCarry(Cpu, N, Operand, Cpu->C, S));
}

// SBC (immediate, register)
// Subtract with Carry subtracts an immediate value or an optionally-shifted register value and
// the value of NOT(Carry flag) from a register value, and writes the result to the destination
// register. It can optionally update the condition flags based on the result.
//   imm T1  1111 0i01 011S nnnn 0iii dddd iiii iiii
//   reg T1  0100 0001 10mm mddd
//   reg T2  1110 1011 011S nnnn 0iii dddd iitt mmmm
// Rd = Rn - operand - !C
// Flags if S: N, Z from result; C = no borrow; V = signed overflow.
static void
CortexmSbc(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, bool S)
{
    CortexmWrite(Cpu, Rd, CortexmAddWithCarry(Cpu, N, ~Operand, Cpu->C, S));
}

// SUB (immediate, register, SP minus immediate)
// Subtract subtracts an immediate value or an optionally-shifted register value from a register
// value, and writes the result to the destination register. It can optionally update the
// condition flags based on the result.
//   imm T1  0001 111i iinn nddd                       SUBS Rd, Rn, #imm3
//   imm T2  0011 1ddd iiii iiii                       SUBS Rdn, #imm8
//   imm T3  1111 0i01 101S nnnn 0iii dddd iiii iiii
//   imm T4  1111 0i10 1010 nnnn 0iii dddd iiii iiii   SUBW, imm12, never sets flags
//   reg T1  0001 101m mmnn nddd
//   reg T2  1110 1011 101S nnnn 0iii dddd iitt mmmm
//   sp  T1  1011 0000 1iii iiii                       SP = SP - imm7 * 4
// Rd = Rn - operand
// Flags if S: N, Z from result; C = no borrow (Rn >= operand unsigned); V = signed overflow.
static void
CortexmSub(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, bool S)
{
    CortexmWrite(Cpu, Rd, CortexmAddWithCarry(Cpu, N, ~Operand, 1, S));
}

// CMP (immediate, register)
// Compare subtracts an immediate value or an optionally-shifted register value from a register
// value. It updates the condition flags based on the result, and discards the result.
//   imm T1  0010 1nnn iiii iiii
//   imm T2  1111 0i01 1011 nnnn 0iii 1111 iiii iiii
//   reg T1  0100 0010 10mm mnnn
//   reg T2  0100 0101 nmmm mnnn                       high registers
//   reg T3  1110 1011 1011 nnnn 0iii 1111 iitt mmmm
// Flags: N, Z, C, V from Rn - operand; C = no borrow.
static void
CortexmCmp(cortexm* Cpu, uint32_t N, uint32_t Operand)
{
    CortexmAddWithCarry(Cpu, N, ~Operand, 1, true);
}

// RSB (immediate, register)
// Reverse Subtract subtracts a register value from an immediate value or an optionally-shifted
// register value, and writes the result to the destination register. It can optionally update
// the condition flags based on the result.
//   imm T1  0100 0010 01nn nddd                       RSBS Rd, Rn, #0 (NEGS)
//   imm T2  1111 0i01 110S nnnn 0iii dddd iiii iiii
//   reg T1  1110 1011 110S nnnn 0iii dddd iitt mmmm
// Rd = operand - Rn
// Flags if S: N, Z from result; C = no borrow; V = signed overflow.
static void
CortexmRsb(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, bool S)
{
    CortexmWrite(Cpu, Rd, CortexmAddWithCarry(Cpu, ~N, Operand, 1, S));
}

// MUL
// Multiply multiplies two register values. The least significant 32 bits of the result are
// written to the destination register. These 32 bits do not depend on whether the source
// register values are considered to be signed values or unsigned values.
//   T1  0100 0011 01nn nddd                           MULS Rdm, Rn, Rdm, flags unless in IT block
//   T2  1111 1011 0000 nnnn 1111 dddd 0000 mmmm       decoded as MLA with Ra = 15
// Rd = (Rn * Rm)<31:0>
// Flags if S: N, Z from result; C, V unchanged.
static void
CortexmMul(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M, bool S)
{
    uint32_t Result = N * M;
    Cpu->R[Rd] = Result;
    Cpu->At   += 1;

    if (S)
        CortexmNz(Cpu, Result);
}

// ADR
// Address to Register adds an immediate value to the PC value, and writes the result to the
// destination register. The PC value is Align(PC, 4), the address of this instruction plus 4.
//   T1  1010 0ddd iiii iiii                           Rd = Align(PC, 4) + imm8 * 4
//   T2  1111 0i10 1010 1111 0iii dddd iiii iiii       Rd = Align(PC, 4) - imm12
//   T3  1111 0i10 0000 1111 0iii dddd iiii iiii       Rd = Align(PC, 4) + imm12
// Flags: unchanged.
static void
CortexmAdr(cortexm* Cpu, uint32_t Rd, uint32_t Imm, bool Add)
{
    uint32_t Base = CortexmLiteralBase(Cpu);
    Cpu->R[Rd] = Add ? Base + Imm : Base - Imm;
}

// MOVT
// Move Top writes an immediate value to the top halfword of the destination register. It does
// not affect the contents of the bottom halfword.
//   T1  1111 0i10 1100 iiii 0iii dddd iiii iiii       imm16 = imm4:i:imm3:imm8
// Rd<31:16> = imm16
// Flags: unchanged.
static void
CortexmMovt(cortexm* Cpu, uint32_t Rd, uint32_t Imm16)
{
    Cpu->R[Rd] = (Cpu->R[Rd] & 0xFFFF) | Imm16 << 16;
}

// SSAT
// Signed Saturate saturates an optionally-shifted signed value to a selectable signed range.
// The Q flag is set to 1 if the operation saturates.
//   T1  1111 0011 00h0 nnnn 0iii dddd ii0b bbbb       h = ASR, bits = sat_imm + 1
// Rd = SignedSat(Rn shifted, bits), range -2^(bits-1) .. 2^(bits-1) - 1
// Flags: Q set if saturated; N, Z, C, V unchanged.
static void
CortexmSsat(cortexm* Cpu, uint32_t Rd, int64_t Operand, uint32_t Bits)
{
    Cpu->R[Rd] = CortexmSaturate(Cpu, Operand, Bits, false);
}

// USAT
// Unsigned Saturate saturates an optionally-shifted signed value to a selected unsigned range.
// The Q flag is set to 1 if the operation saturates.
//   T1  1111 0011 10h0 nnnn 0iii dddd ii0b bbbb       h = ASR, bits = sat_imm
// Rd = UnsignedSat(Rn shifted, bits), range 0 .. 2^bits - 1
// Flags: Q set if saturated; N, Z, C, V unchanged.
static void
CortexmUsat(cortexm* Cpu, uint32_t Rd, int64_t Operand, uint32_t Bits)
{
    Cpu->R[Rd] = CortexmSaturate(Cpu, Operand, Bits, true);
}

// SBFX
// Signed Bit Field Extract extracts any number of adjacent bits at any position from one
// register, sign extends them to 32 bits, and writes the result to the destination register.
//   T1  1111 0011 0100 nnnn 0iii dddd ii0w wwww       lsb = imm3:imm2, width = widthm1 + 1
// Rd = SignExtend(Rn<lsb + width - 1:lsb>)
// Flags: unchanged.
static void
CortexmSbfx(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Lsb, uint32_t Width)
{
    Cpu->R[Rd] = (uint32_t)((int32_t)(N << (32 - Lsb - Width)) >> (32 - Width));
}

// UBFX
// Unsigned Bit Field Extract extracts any number of adjacent bits at any position from one
// register, zero extends them to 32 bits, and writes the result to the destination register.
//   T1  1111 0011 1100 nnnn 0iii dddd ii0w wwww       lsb = imm3:imm2, width = widthm1 + 1
// Rd = ZeroExtend(Rn<lsb + width - 1:lsb>)
// Flags: unchanged.
static void
CortexmUbfx(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Lsb, uint32_t Width)
{
    uint32_t Mask = Width == 32 ? 0xFFFFFFFF : (1u << Width) - 1;
    Cpu->R[Rd] = (N >> Lsb) & Mask;
}

// BFI
// Bit Field Insert copies any number of low order bits from a register into the same number of
// adjacent bits at any position in the destination register.
//   T1  1111 0011 0110 nnnn 0iii dddd ii0m mmmm       lsb = imm3:imm2, msb = msb, nnnn != 1111
// Rd<msb:lsb> = Rn<msb - lsb:0>
// Flags: unchanged.
static void
CortexmBfi(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Lsb, uint32_t Msb)
{
    uint32_t Width = Msb - Lsb + 1;
    uint32_t Mask = (Width == 32 ? 0xFFFFFFFF : (1u << Width) - 1) << Lsb;
    Cpu->R[Rd] = (Cpu->R[Rd] & ~Mask) | ((N << Lsb) & Mask);
}

// BFC
// Bit Field Clear clears any number of adjacent bits at any position in a register, without
// affecting the other bits in the register.
//   T1  1111 0011 0110 1111 0iii dddd ii0m mmmm       lsb = imm3:imm2, msb = msb
// Rd<msb:lsb> = 0
// Flags: unchanged.
static void
CortexmBfc(cortexm* Cpu, uint32_t Rd, uint32_t Lsb, uint32_t Msb)
{
    CortexmBfi(Cpu, Rd, 0, Lsb, Msb);
}

// PKHBT, PKHTB
// Pack Halfword combines one halfword of its first operand with the other halfword of its
// shifted second operand.
//   T1  1110 1010 110S nnnn 0iii dddd iiT0 mmmm       T = 0 PKHBT (LSL), T = 1 PKHTB (ASR), S = 0
// PKHBT: Rd = operand<31:16> : Rn<15:0>
// PKHTB: Rd = Rn<31:16> : operand<15:0>
// Flags: unchanged.
static void
CortexmPkh(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t Operand, bool Top)
{
    if (Top) {
        Cpu->R[Rd] = (N & 0xFFFF0000) | (Operand & 0xFFFF);
    } else {
        Cpu->R[Rd] = (Operand & 0xFFFF0000) | (N & 0xFFFF);
    }
}

// SXTH, SXTAH
// Signed Extend Halfword extracts a 16-bit value from a register, sign extends it to 32 bits,
// and writes the result to the destination register. You can specify a rotation by 0, 8, 16, or
// 24 bits before extracting the 16-bit value. SXTAH also adds the result to a register.
//   T1  1011 0010 00mm mddd                           SXTH Rd, Rm
//   T2  1111 1010 0000 nnnn 1111 dddd 10rr mmmm       nnnn = 1111 is SXTH, rotation = rr * 8
// Rd = Rn + SignExtend(ROR(Rm, rotation)<15:0>)
// Flags: unchanged.
static void
CortexmSxth(cortexm* Cpu, uint32_t Rd, uint32_t Add, uint32_t Rotated)
{
    Cpu->R[Rd] = Add + CortexmSignExtend(Rotated, 16);
}

// UXTH, UXTAH
// Unsigned Extend Halfword extracts a 16-bit value from a register, zero extends it to 32 bits,
// and writes the result to the destination register. You can specify a rotation by 0, 8, 16, or
// 24 bits before extracting the 16-bit value. UXTAH also adds the result to a register.
//   T1  1011 0010 10mm mddd                           UXTH Rd, Rm
//   T2  1111 1010 0001 nnnn 1111 dddd 10rr mmmm       nnnn = 1111 is UXTH
// Rd = Rn + ZeroExtend(ROR(Rm, rotation)<15:0>)
// Flags: unchanged.
static void
CortexmUxth(cortexm* Cpu, uint32_t Rd, uint32_t Add, uint32_t Rotated)
{
    Cpu->R[Rd] = Add + (Rotated & 0xFFFF);
}

// SXTB, SXTAB
// Signed Extend Byte extracts an 8-bit value from a register, sign extends it to 32 bits, and
// writes the result to the destination register. You can specify a rotation by 0, 8, 16, or 24
// bits before extracting the 8-bit value. SXTAB also adds the result to a register.
//   T1  1011 0010 01mm mddd                           SXTB Rd, Rm
//   T2  1111 1010 0100 nnnn 1111 dddd 10rr mmmm       nnnn = 1111 is SXTB
// Rd = Rn + SignExtend(ROR(Rm, rotation)<7:0>)
// Flags: unchanged.
static void
CortexmSxtb(cortexm* Cpu, uint32_t Rd, uint32_t Add, uint32_t Rotated)
{
    Cpu->R[Rd] = Add + CortexmSignExtend(Rotated, 8);
}

// UXTB, UXTAB
// Unsigned Extend Byte extracts an 8-bit value from a register, zero extends it to 32 bits, and
// writes the result to the destination register. You can specify a rotation by 0, 8, 16, or 24
// bits before extracting the 8-bit value. UXTAB also adds the result to a register.
//   T1  1011 0010 11mm mddd                           UXTB Rd, Rm
//   T2  1111 1010 0101 nnnn 1111 dddd 10rr mmmm       nnnn = 1111 is UXTB
// Rd = Rn + ZeroExtend(ROR(Rm, rotation)<7:0>)
// Flags: unchanged.
static void
CortexmUxtb(cortexm* Cpu, uint32_t Rd, uint32_t Add, uint32_t Rotated)
{
    Cpu->R[Rd] = Add + (Rotated & 0xFF);
}

// SXTB16, SXTAB16
// Signed Extend Byte 16 extracts two 8-bit values from a register, sign extends them to 16 bits
// each, and writes the results to the destination register. You can specify a rotation by 0, 8,
// 16, or 24 bits before extracting the 8-bit values. SXTAB16 also adds the halfwords of a register.
//   T1  1111 1010 0010 nnnn 1111 dddd 10rr mmmm       nnnn = 1111 is SXTB16
// Rd<15:0> = Rn<15:0> + SignExtend(rotated<7:0>), Rd<31:16> = Rn<31:16> + SignExtend(rotated<23:16>)
// Flags: unchanged.
static void
CortexmSxtb16(cortexm* Cpu, uint32_t Rd, uint32_t Add, uint32_t Rotated)
{
    uint32_t Low = (CortexmSignExtend(Rotated & 0xFF, 8) + Add) & 0xFFFF;
    uint32_t High = CortexmSignExtend((Rotated >> 16) & 0xFF, 8) + (Add >> 16);
    Cpu->R[Rd] = High << 16 | Low;
}

// UXTB16, UXTAB16
// Unsigned Extend Byte 16 extracts two 8-bit values from a register, zero extends them to 16
// bits each, and writes the results to the destination register. You can specify a rotation by
// 0, 8, 16, or 24 bits before extracting the 8-bit values. UXTAB16 also adds the halfwords of a
// register.
//   T1  1111 1010 0011 nnnn 1111 dddd 10rr mmmm       nnnn = 1111 is UXTB16
// Rd<15:0> = Rn<15:0> + rotated<7:0>, Rd<31:16> = Rn<31:16> + rotated<23:16>
// Flags: unchanged.
static void
CortexmUxtb16(cortexm* Cpu, uint32_t Rd, uint32_t Add, uint32_t Rotated)
{
    uint32_t Low = ((Rotated & 0xFF) + Add) & 0xFFFF;
    uint32_t High = ((Rotated >> 16) & 0xFF) + (Add >> 16);
    Cpu->R[Rd] = High << 16 | Low;
}

// REV
// Byte-Reverse Word reverses the byte order in a 32-bit register.
//   T1  1011 1010 00mm mddd
//   T2  1111 1010 1001 mmmm 1111 dddd 1000 mmmm
// Rd = Rm<7:0> : Rm<15:8> : Rm<23:16> : Rm<31:24>
// Flags: unchanged.
static void
CortexmRev(cortexm* Cpu, uint32_t Rd, uint32_t M)
{
    Cpu->R[Rd] = ByteSwap32(M);
}

// REV16
// Byte-Reverse Packed Halfword reverses the byte order in each 16-bit halfword of a 32-bit
// register.
//   T1  1011 1010 01mm mddd
//   T2  1111 1010 1001 mmmm 1111 dddd 1001 mmmm
// Rd = Rm<23:16> : Rm<31:24> : Rm<7:0> : Rm<15:8>
// Flags: unchanged.
static void
CortexmRev16(cortexm* Cpu, uint32_t Rd, uint32_t M)
{
    Cpu->R[Rd] = (M & 0xFF00FF00) >> 8 | (M & 0x00FF00FF) << 8;
}

// REVSH
// Byte-Reverse Signed Halfword reverses the byte order in the lower 16-bit halfword of a 32-bit
// register, and sign extends the result to 32 bits.
//   T1  1011 1010 11mm mddd
//   T2  1111 1010 1001 mmmm 1111 dddd 1011 mmmm
// Rd = SignExtend(Rm<7:0> : Rm<15:8>)
// Flags: unchanged.
static void
CortexmRevsh(cortexm* Cpu, uint32_t Rd, uint32_t M)
{
    Cpu->R[Rd] = CortexmSignExtend((M & 0xFF) << 8 | ((M >> 8) & 0xFF), 16);
}

// RBIT
// Reverse Bits reverses the bit order in a 32-bit register.
//   T1  1111 1010 1001 mmmm 1111 dddd 1010 mmmm
// Rd<31 - i> = Rm<i>
// Flags: unchanged.
static void
CortexmRbit(cortexm* Cpu, uint32_t Rd, uint32_t M)
{
    uint32_t Result = 0;

    for (uint32_t i = 0; i < 32; ++i)
        Result |= ((M >> i) & 1) << (31 - i);

    Cpu->R[Rd] = Result;
}

// CLZ
// Count Leading Zeros returns the number of binary zero bits before the first binary one bit in
// a value.
//   T1  1111 1010 1011 mmmm 1111 dddd 1000 mmmm
// Rd = number of leading zeros in Rm, 32 for Rm = 0
// Flags: unchanged.
static void
CortexmClz(cortexm* Cpu, uint32_t Rd, uint32_t M)
{
    Cpu->R[Rd] = M ? 31 - BitScanReverse32(M) : 32;
}

// QADD
// Saturating Add adds two register values, saturates the result to the 32-bit signed integer
// range -2^31 <= x <= 2^31 - 1, and writes the result to the destination register. If saturation
// occurs, it sets the Q flag in the APSR.
//   T1  1111 1010 1000 nnnn 1111 dddd 1000 mmmm
// Rd = SignedSat(Rm + Rn, 32)
// Flags: Q set if saturated; N, Z, C, V unchanged.
static void
CortexmQadd(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t N)
{
    Cpu->R[Rd] = CortexmSaturate(Cpu, (int64_t)(int32_t)M + (int32_t)N, 32, false);
}

// QDADD
// Saturating Double and Add adds a doubled register value to another register value, and writes
// the result to the destination register. Both the doubling and the addition have their results
// saturated to the 32-bit signed integer range. If saturation occurs in either operation, it
// sets the Q flag in the APSR.
//   T1  1111 1010 1000 nnnn 1111 dddd 1001 mmmm
// Rd = SignedSat(Rm + SignedSat(2 * Rn, 32), 32)
// Flags: Q set if either step saturated; N, Z, C, V unchanged.
static void
CortexmQdadd(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t N)
{
    int32_t Doubled = (int32_t)CortexmSaturate(Cpu, (int64_t)(int32_t)N * 2, 32, false);
    Cpu->R[Rd] = CortexmSaturate(Cpu, (int64_t)(int32_t)M + Doubled, 32, false);
}

// QSUB
// Saturating Subtract subtracts one register value from another register value, saturates the
// result to the 32-bit signed integer range -2^31 <= x <= 2^31 - 1, and writes the result to the
// destination register. If saturation occurs, it sets the Q flag in the APSR.
//   T1  1111 1010 1000 nnnn 1111 dddd 1010 mmmm
// Rd = SignedSat(Rm - Rn, 32)
// Flags: Q set if saturated; N, Z, C, V unchanged.
static void
CortexmQsub(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t N)
{
    Cpu->R[Rd] = CortexmSaturate(Cpu, (int64_t)(int32_t)M - (int32_t)N, 32, false);
}

// QDSUB
// Saturating Double and Subtract subtracts a doubled register value from another register value,
// and writes the result to the destination register. Both the doubling and the subtraction have
// their results saturated to the 32-bit signed integer range. If saturation occurs in either
// operation, it sets the Q flag in the APSR.
//   T1  1111 1010 1000 nnnn 1111 dddd 1011 mmmm
// Rd = SignedSat(Rm - SignedSat(2 * Rn, 32), 32)
// Flags: Q set if either step saturated; N, Z, C, V unchanged.
static void
CortexmQdsub(cortexm* Cpu, uint32_t Rd, uint32_t M, uint32_t N)
{
    int32_t Doubled = (int32_t)CortexmSaturate(Cpu, (int64_t)(int32_t)N * 2, 32, false);
    Cpu->R[Rd] = CortexmSaturate(Cpu, (int64_t)(int32_t)M - Doubled, 32, false);
}

// MLA
// Multiply Accumulate multiplies two register values, and adds a third register value. The least
// significant 32 bits of the result are written to the destination register. These 32 bits do
// not depend on whether the source register values are considered to be signed values or
// unsigned values.
//   T1  1111 1011 0000 nnnn aaaa dddd 0000 mmmm       aaaa = 1111 is MUL T2
// Rd = (Rn * Rm + Ra)<31:0>
// Flags: unchanged.
static void
CortexmMla(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M, uint32_t A)
{
    CortexmProduct(Cpu, Rd, N * M + A);
}

// MLS
// Multiply and Subtract multiplies two register values, and subtracts the product from a third
// register value. The least significant 32 bits of the result are written to the destination
// register. These 32 bits do not depend on whether the source register values are considered to
// be signed values or unsigned values.
//   T1  1111 1011 0000 nnnn aaaa dddd 0001 mmmm
// Rd = (Ra - Rn * Rm)<31:0>
// Flags: unchanged.
static void
CortexmMls(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M, uint32_t A)
{
    CortexmProduct(Cpu, Rd, A - N * M);
}

// SMLABB, SMLABT, SMLATB, SMLATT (SMULBB, SMULBT, SMULTB, SMULTT)
// Signed Multiply Accumulate (halfwords) performs a signed multiply accumulate operation. The
// multiply acts on two signed 16-bit quantities, taken from either the bottom or the top half of
// their respective source registers. The other halves of these source registers are ignored. The
// 32-bit product is added to a 32-bit accumulate value and the result is written to the
// destination register. If overflow occurs during the addition of the accumulate value, the
// instruction sets the Q flag in the APSR. It is not possible for overflow to occur during the
// multiplication.
//   T1  1111 1011 0001 nnnn aaaa dddd 00NM mmmm       N, M pick the top halves; aaaa = 1111 is SMUL<x><y>
// Rd = Rn<x> * Rm<y> + Ra
// Flags: Q set if the accumulation overflows; N, Z, C, V unchanged.
static void
CortexmSmla(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M, uint32_t A, bool NTop, bool MTop)
{
    int64_t Result = (int64_t)CortexmHalf(N, NTop) * CortexmHalf(M, MTop) + (int32_t)A;
    if (Result != (int32_t)Result)
        Cpu->Q = 1;

    CortexmProduct(Cpu, Rd, (uint32_t)Result);
}

// SMLAWB, SMLAWT (SMULWB, SMULWT)
// Signed Multiply Accumulate (word by halfword) performs a signed multiply accumulate operation.
// The multiply acts on a signed 32-bit quantity and a signed 16-bit quantity. The signed 16-bit
// quantity is taken from either the bottom or the top half of its source register. The other
// half of the second source register is ignored. The top 32 bits of the 48-bit product are added
// to a 32-bit accumulate value and the result is written to the destination register. The bottom
// 16 bits of the 48-bit product are ignored. If overflow occurs during the addition of the
// accumulate value, the instruction sets the Q flag in the APSR.
//   T1  1111 1011 0011 nnnn aaaa dddd 000M mmmm       aaaa = 1111 is SMULW<y>
// Rd = (Rn * Rm<y>)<47:16> + Ra
// Flags: Q set if the accumulation overflows; N, Z, C, V unchanged.
static void
CortexmSmlaw(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M, uint32_t A, bool MTop)
{
    int64_t Result = (((int64_t)(int32_t)N * CortexmHalf(M, MTop)) >> 16) + (int32_t)A;
    if (Result != (int32_t)Result)
        Cpu->Q = 1;

    CortexmProduct(Cpu, Rd, (uint32_t)Result);
}

// SMMLA, SMMLAR (SMMUL, SMMULR)
// Signed Most Significant Word Multiply Accumulate multiplies two signed 32-bit values, extracts
// the most significant 32 bits of the result, and adds an accumulate value. Optionally, the
// instruction can specify that the result is rounded, instead of being truncated. In this case,
// the constant 0x80000000 is added to the product before the high word is extracted.
//   T1  1111 1011 0101 nnnn aaaa dddd 000R mmmm       aaaa = 1111 is SMMUL
// Rd = ((Ra << 32) + Rn * Rm (+ 0x80000000 if R))<63:32>
// Flags: unchanged.
static void
CortexmSmmla(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M, uint32_t A, bool Round)
{
    int64_t Result = ((int64_t)A << 32) + (int64_t)(int32_t)N * (int32_t)M;
    if (Round)
        Result += 0x80000000;

    CortexmProduct(Cpu, Rd, (uint32_t)((uint64_t)Result >> 32));
}

// SMMLS, SMMLSR
// Signed Most Significant Word Multiply Subtract multiplies two signed 32-bit values, subtracts
// the result from a 32-bit accumulate value that is shifted left by 32 bits, and extracts the
// most significant 32 bits of the result of that subtraction. Optionally, the instruction can
// specify that the result of the instruction is rounded instead of being truncated. In this
// case, the constant 0x80000000 is added to the result of the subtraction before the high word
// is extracted.
//   T1  1111 1011 0110 nnnn aaaa dddd 000R mmmm
// Rd = ((Ra << 32) - Rn * Rm (+ 0x80000000 if R))<63:32>
// Flags: unchanged.
static void
CortexmSmmls(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M, uint32_t A, bool Round)
{
    int64_t Result = ((int64_t)A << 32) - (int64_t)(int32_t)N * (int32_t)M;
    if (Round)
        Result += 0x80000000;

    CortexmProduct(Cpu, Rd, (uint32_t)((uint64_t)Result >> 32));
}

// SMULL
// Signed Multiply Long multiplies two 32-bit signed values to produce a 64-bit result.
//   T1  1111 1011 1000 nnnn llll hhhh 0000 mmmm
// RdHi:RdLo = Rn * Rm (signed)
// Flags: unchanged.
static void
CortexmSmull(cortexm* Cpu, uint32_t Lo, uint32_t Hi, uint32_t N, uint32_t M)
{
    uint64_t Result = (uint64_t)((int64_t)(int32_t)N * (int32_t)M);
    CortexmProduct(Cpu, Lo, (uint32_t)Result);
    CortexmProduct(Cpu, Hi, (uint32_t)(Result >> 32));
}

// UMULL
// Unsigned Multiply Long multiplies two 32-bit unsigned values to produce a 64-bit result.
//   T1  1111 1011 1010 nnnn llll hhhh 0000 mmmm
// RdHi:RdLo = Rn * Rm (unsigned)
// Flags: unchanged.
static void
CortexmUmull(cortexm* Cpu, uint32_t Lo, uint32_t Hi, uint32_t N, uint32_t M)
{
    uint64_t Result = (uint64_t)N * M;
    CortexmProduct(Cpu, Lo, (uint32_t)Result);
    CortexmProduct(Cpu, Hi, (uint32_t)(Result >> 32));
}

// SMLAL
// Signed Multiply Accumulate Long multiplies two signed 32-bit values to produce a 64-bit value,
// and accumulates this with a 64-bit value.
//   T1  1111 1011 1100 nnnn llll hhhh 0000 mmmm
// RdHi:RdLo = RdHi:RdLo + Rn * Rm (signed)
// Flags: unchanged.
static void
CortexmSmlal(cortexm* Cpu, uint32_t Lo, uint32_t Hi, uint32_t N, uint32_t M)
{
    uint64_t Accumulate = (uint64_t)Cpu->R[Hi] << 32 | Cpu->R[Lo];
    uint64_t Result = Accumulate + (uint64_t)((int64_t)(int32_t)N * (int32_t)M);
    CortexmProduct(Cpu, Lo, (uint32_t)Result);
    CortexmProduct(Cpu, Hi, (uint32_t)(Result >> 32));
}

// UMLAL
// Unsigned Multiply Accumulate Long multiplies two unsigned 32-bit values to produce a 64-bit
// value, and accumulates this with a 64-bit value.
//   T1  1111 1011 1110 nnnn llll hhhh 0000 mmmm
// RdHi:RdLo = RdHi:RdLo + Rn * Rm (unsigned)
// Flags: unchanged.
static void
CortexmUmlal(cortexm* Cpu, uint32_t Lo, uint32_t Hi, uint32_t N, uint32_t M)
{
    uint64_t Accumulate = (uint64_t)Cpu->R[Hi] << 32 | Cpu->R[Lo];
    uint64_t Result = Accumulate + (uint64_t)N * M;
    CortexmProduct(Cpu, Lo, (uint32_t)Result);
    CortexmProduct(Cpu, Hi, (uint32_t)(Result >> 32));
}

// UMAAL
// Unsigned Multiply Accumulate Accumulate Long multiplies two unsigned 32-bit values to produce a
// 64-bit value, adds two unsigned 32-bit values, and writes the 64-bit result to two registers.
//   T1  1111 1011 1110 nnnn llll hhhh 0110 mmmm
// RdHi:RdLo = Rn * Rm + RdLo + RdHi (unsigned)
// Flags: unchanged.
static void
CortexmUmaal(cortexm* Cpu, uint32_t Lo, uint32_t Hi, uint32_t N, uint32_t M)
{
    uint64_t Result = (uint64_t)N * M + Cpu->R[Lo] + Cpu->R[Hi];
    CortexmProduct(Cpu, Lo, (uint32_t)Result);
    CortexmProduct(Cpu, Hi, (uint32_t)(Result >> 32));
}

// SDIV
// Signed Divide divides a 32-bit signed integer register value by a 32-bit signed integer
// register value, and writes the result to the destination register. The condition code flags
// are not affected.
//   T1  1111 1011 1001 nnnn 1111 dddd 1111 mmmm
// Rd = Rn / Rm rounded towards zero; 0 for Rm = 0 (CCR.DIV_0_TRP clear); INT32_MIN / -1 = INT32_MIN
// Flags: unchanged.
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

// UDIV
// Unsigned Divide divides a 32-bit unsigned integer register value by a 32-bit unsigned integer
// register value, and writes the result to the destination register. The condition code flags
// are not affected.
//   T1  1111 1011 1011 nnnn 1111 dddd 1111 mmmm
// Rd = Rn / Rm rounded towards zero; 0 for Rm = 0 (CCR.DIV_0_TRP clear)
// Flags: unchanged.
static void
CortexmUdiv(cortexm* Cpu, uint32_t Rd, uint32_t N, uint32_t M)
{
    Cpu->At   += CortexmDivideCycles(N, M) - 1;
    Cpu->R[Rd] = M ? N / M : 0;
}

// B
// Branch causes a branch to a target address.
//   T1  1101 cccc iiii iiii                           conditional, imm8:0, cccc != 111x
//   T2  1110 0iii iiii iiii                           imm11:0
//   T3  1111 0Scc ccii iiii 10J0 Jiii iiii iiii       conditional, S:J2:J1:imm6:imm11:0
//   T4  1111 0Sii iiii iiii 10J1 Jiii iiii iiii       S:I1:I2:imm10:imm11:0, In = !(Jn ^ S)
// PC = PC + 4 + offset, when the condition passes
// Flags: unchanged.
static void
CortexmB(cortexm* Cpu, uint32_t Offset)
{
    CortexmBranchWritePc(Cpu, Cpu->R[15] + 4 + Offset);
}

// BL
// Branch with Link (immediate) calls a subroutine at a PC-relative address.
//   T1  1111 0Sii iiii iiii 11J1 Jiii iiii iiii       S:I1:I2:imm10:imm11:0, In = !(Jn ^ S)
// LR = next instruction | 1, PC = PC + 4 + offset
// Flags: unchanged.
static void
CortexmBl(cortexm* Cpu, uint32_t Offset)
{
    Cpu->R[14] = Cpu->NextPc | 1;
    CortexmBranchWritePc(Cpu, Cpu->R[15] + 4 + Offset);
}

// BX
// Branch and Exchange causes a branch to an address and instruction set specified by a register.
// Bit[0] must be 1 for Thumb. In Handler mode an EXC_RETURN value (0xFFxxxxxx) returns from the
// exception.
//   T1  0100 0111 0mmm m000
// PC = Rm & ~1
// Flags: unchanged, except an exception return restores them from the stacked xPSR.
static void
CortexmBx(cortexm* Cpu, uint32_t M)
{
    CortexmBxWritePc(Cpu, M);
}

// BLX (register)
// Branch with Link and Exchange calls a subroutine at an address and instruction set specified by
// a register. Bit[0] must be 1 for Thumb.
//   T1  0100 0111 1mmm m000
// LR = next instruction | 1, PC = Rm & ~1
// Flags: unchanged.
static void
CortexmBlx(cortexm* Cpu, uint32_t M)
{
    Cpu->R[14] = Cpu->NextPc | 1;
    CortexmBxWritePc(Cpu, M);
}

// CBNZ, CBZ
// Compare and Branch on Nonzero and Compare and Branch on Zero compare the value in a register
// with zero, and conditionally branch forward a constant value. They do not affect the condition
// flags.
//   T1  1011 o0i1 iiii innn                           o = 1 CBNZ, offset = i:imm5:0
// if (Rn != 0) == nonzero: PC = PC + 4 + offset
// Flags: unchanged.
static void
CortexmCbz(cortexm* Cpu, uint32_t N, uint32_t Offset, bool NonZero)
{
    if ((N != 0) == NonZero)
        CortexmBranchWritePc(Cpu, Cpu->R[15] + 4 + Offset);
}

// TBB, TBH
// Table Branch Byte or Halfword causes a PC-relative forward branch using a table of single byte
// or halfword offsets. A base register provides a pointer to the table, and a second register
// supplies an index into the table. The branch length is twice the value returned from the table.
//   T1  1110 1000 1101 nnnn 1111 0000 000h mmmm       h = 1 TBH
// TBB: PC = PC + 4 + 2 * byte[Rn + Rm]
// TBH: PC = PC + 4 + 2 * halfword[Rn + 2 * Rm]
// Flags: unchanged.
static void
CortexmTbb(cortexm* Cpu, uint32_t Base, uint32_t Index, bool Half)
{
    uint32_t Offset = Half ? CortexmLoad(Cpu, Base + Index * 2, 2) : CortexmLoad(Cpu, Base + Index, 1);
    CortexmBranchWritePc(Cpu, Cpu->R[15] + 4 + Offset * 2);
}

// IT
// If Then makes up to four following instructions (the IT block) conditional. The conditions for
// the instructions in the IT block are the same as, or the inverse of, the condition the IT
// instruction specifies for the first instruction in the block.
//   T1  1011 1111 cccc mmmm                           mmmm != 0000
// ITSTATE = firstcond:mask
// Flags: unchanged; 16-bit instructions inside the block do not set flags.
static void
CortexmIt(cortexm* Cpu, uint32_t FirstMask)
{
    Cpu->It = FirstMask;
}

// LDR (immediate, literal, register)
// Load Register calculates an address from a base register value and an immediate offset or an
// optionally-shifted register offset (or from the PC for a literal), loads a word from memory,
// and writes it to a register. A load to the PC branches like BX.
//   imm T1  0110 1iii iinn nttt                       [Rn, #imm5 * 4]
//   imm T2  1001 1ttt iiii iiii                       [SP, #imm8 * 4]
//   imm T3  1111 1000 1101 nnnn tttt iiii iiii iiii   [Rn, #imm12]
//   imm T4  1111 1000 0101 nnnn tttt 1PUW iiii iiii   [Rn, #+/-imm8] with pre/post index
//   lit T1  0100 1ttt iiii iiii                       [Align(PC, 4) + imm8 * 4]
//   lit T2  1111 1000 U101 1111 tttt iiii iiii iiii   [Align(PC, 4) +/- imm12]
//   reg T1  0101 100m mmnn nttt                       [Rn, Rm]
//   reg T2  1111 1000 0101 nnnn tttt 0000 00ii mmmm   [Rn, Rm, LSL #imm2]
// Rt = word[address]
// Flags: unchanged.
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

// LDRH (immediate, literal, register)
// Load Register Halfword calculates an address from a base register value and an immediate
// offset or an optionally-shifted register offset, loads a halfword from memory, zero extends it
// to form a 32-bit word, and writes it to a register.
//   imm T1  1000 1iii iinn nttt                       [Rn, #imm5 * 2]
//   imm T2  1111 1000 1011 nnnn tttt iiii iiii iiii
//   imm T3  1111 1000 0011 nnnn tttt 1PUW iiii iiii
//   lit T1  1111 1000 U011 1111 tttt iiii iiii iiii
//   reg T1  0101 101m mmnn nttt
//   reg T2  1111 1000 0011 nnnn tttt 0000 00ii mmmm
// Rt = ZeroExtend(halfword[address])
// Flags: unchanged.
static void
CortexmLdrh(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    CortexmSetLoaded(Cpu, Rt, CortexmLoad(Cpu, Address, 2));
}

// LDRSH (immediate, literal, register)
// Load Register Signed Halfword calculates an address from a base register value and an
// immediate offset or an optionally-shifted register offset, loads a halfword from memory, sign
// extends it to form a 32-bit word, and writes it to a register.
//   imm T1  1111 1001 1011 nnnn tttt iiii iiii iiii
//   imm T2  1111 1001 0011 nnnn tttt 1PUW iiii iiii
//   lit T1  1111 1001 U011 1111 tttt iiii iiii iiii
//   reg T1  0101 111m mmnn nttt
//   reg T2  1111 1001 0011 nnnn tttt 0000 00ii mmmm
// Rt = SignExtend(halfword[address])
// Flags: unchanged.
static void
CortexmLdrsh(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    CortexmSetLoaded(Cpu, Rt, CortexmSignExtend(CortexmLoad(Cpu, Address, 2), 16));
}

// LDRB (immediate, literal, register)
// Load Register Byte calculates an address from a base register value and an immediate offset or
// an optionally-shifted register offset, loads a byte from memory, zero extends it to form a
// 32-bit word, and writes it to a register.
//   imm T1  0111 1iii iinn nttt                       [Rn, #imm5]
//   imm T2  1111 1000 1001 nnnn tttt iiii iiii iiii
//   imm T3  1111 1000 0001 nnnn tttt 1PUW iiii iiii
//   lit T1  1111 1000 U001 1111 tttt iiii iiii iiii
//   reg T1  0101 110m mmnn nttt
//   reg T2  1111 1000 0001 nnnn tttt 0000 00ii mmmm
// Rt = ZeroExtend(byte[address])
// Flags: unchanged.
static void
CortexmLdrb(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    CortexmSetLoaded(Cpu, Rt, CortexmLoad(Cpu, Address, 1));
}

// LDRSB (immediate, literal, register)
// Load Register Signed Byte calculates an address from a base register value and an immediate
// offset or an optionally-shifted register offset, loads a byte from memory, sign extends it to
// form a 32-bit word, and writes it to a register.
//   imm T1  1111 1001 1001 nnnn tttt iiii iiii iiii
//   imm T2  1111 1001 0001 nnnn tttt 1PUW iiii iiii
//   lit T1  1111 1001 U001 1111 tttt iiii iiii iiii
//   reg T1  0101 011m mmnn nttt
//   reg T2  1111 1001 0001 nnnn tttt 0000 00ii mmmm
// Rt = SignExtend(byte[address])
// Flags: unchanged.
static void
CortexmLdrsb(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    CortexmSetLoaded(Cpu, Rt, CortexmSignExtend(CortexmLoad(Cpu, Address, 1), 8));
}

// STR (immediate, register)
// Store Register calculates an address from a base register value and an immediate offset or an
// optionally-shifted register offset, and stores a word from a register to memory.
//   imm T1  0110 0iii iinn nttt                       [Rn, #imm5 * 4]
//   imm T2  1001 0ttt iiii iiii                       [SP, #imm8 * 4]
//   imm T3  1111 1000 1100 nnnn tttt iiii iiii iiii
//   imm T4  1111 1000 0100 nnnn tttt 1PUW iiii iiii
//   reg T1  0101 000m mmnn nttt
//   reg T2  1111 1000 0100 nnnn tttt 0000 00ii mmmm
// word[address] = Rt
// Flags: unchanged.
static void
CortexmStr(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    CortexmStore(Cpu, Address, Cpu->R[Rt], 4);
}

// STRH (immediate, register)
// Store Register Halfword calculates an address from a base register value and an immediate
// offset or an optionally-shifted register offset, and stores a halfword from a register to
// memory.
//   imm T1  1000 0iii iinn nttt                       [Rn, #imm5 * 2]
//   imm T2  1111 1000 1010 nnnn tttt iiii iiii iiii
//   imm T3  1111 1000 0010 nnnn tttt 1PUW iiii iiii
//   reg T1  0101 001m mmnn nttt
//   reg T2  1111 1000 0010 nnnn tttt 0000 00ii mmmm
// halfword[address] = Rt<15:0>
// Flags: unchanged.
static void
CortexmStrh(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    CortexmStore(Cpu, Address, Cpu->R[Rt], 2);
}

// STRB (immediate, register)
// Store Register Byte calculates an address from a base register value and an immediate offset or
// an optionally-shifted register offset, and stores a byte from a register to memory.
//   imm T1  0111 0iii iinn nttt                       [Rn, #imm5]
//   imm T2  1111 1000 1000 nnnn tttt iiii iiii iiii
//   imm T3  1111 1000 0000 nnnn tttt 1PUW iiii iiii
//   reg T1  0101 010m mmnn nttt
//   reg T2  1111 1000 0000 nnnn tttt 0000 00ii mmmm
// byte[address] = Rt<7:0>
// Flags: unchanged.
static void
CortexmStrb(cortexm* Cpu, uint32_t Rt, uint32_t Address)
{
    CortexmStore(Cpu, Address, Cpu->R[Rt], 1);
}

// LDRD (immediate, literal)
// Load Register Dual calculates an address from a base register value and an immediate offset,
// loads two words from memory, and writes them to two registers.
//   imm T1  1110 100P U1W1 nnnn tttt TTTT iiii iiii   [Rn, #+/-imm8 * 4], nnnn = 1111 is literal
// Rt = word[address], Rt2 = word[address + 4]
// Flags: unchanged.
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

// STRD (immediate)
// Store Register Dual calculates an address from a base register value and an immediate offset,
// and stores two words from two registers to memory.
//   imm T1  1110 100P U1W0 nnnn tttt TTTT iiii iiii
// word[address] = Rt, word[address + 4] = Rt2
// Flags: unchanged.
static void
CortexmStrd(cortexm* Cpu, uint32_t Rt, uint32_t Rt2, uint32_t Address)
{
    CortexmStore(Cpu, Address, Cpu->R[Rt], 4);
    CortexmStore(Cpu, Address + 4, Cpu->R[Rt2], 4);
}

// LDM, LDMIA, LDMFD
// Load Multiple loads multiple registers from consecutive memory locations using an address from
// a base register. The consecutive memory locations start at this address, and the address just
// above the highest of those locations can optionally be written back to the base register. A
// load of the PC branches like BX.
//   T1  1100 1nnn rrrr rrrr                           writeback unless Rn is in the list
//   T2  1110 1000 10W1 nnnn PM0r rrrr rrrr rrrr
// R[list] = words[Rn ...], Rn = Rn + 4 * count if writeback
// Flags: unchanged.
static void
CortexmLdm(cortexm* Cpu, uint32_t Rn, uint32_t List, bool Writeback)
{
    uint32_t Address = CortexmReg(Cpu, Rn);
    bool Write = Writeback && !((List >> Rn) & 1);
    CortexmLoadMultiple(Cpu, Rn, Address, List, Write, Address + 4 * CortexmCount(List));
}

// LDMDB, LDMEA
// Load Multiple Decrement Before loads multiple registers from consecutive memory locations
// using an address from a base register. The consecutive memory locations end just below this
// address, and the address of the lowest of those locations can optionally be written back to
// the base register.
//   T1  1110 1001 00W1 nnnn PM0r rrrr rrrr rrrr
// R[list] = words[Rn - 4 * count ...], Rn = Rn - 4 * count if writeback
// Flags: unchanged.
static void
CortexmLdmdb(cortexm* Cpu, uint32_t Rn, uint32_t List, bool Writeback)
{
    uint32_t Address = CortexmReg(Cpu, Rn) - 4 * CortexmCount(List);
    CortexmLoadMultiple(Cpu, Rn, Address, List, Writeback && !((List >> Rn) & 1), Address);
}

// STM, STMIA, STMEA
// Store Multiple stores multiple registers to consecutive memory locations using an address from
// a base register. The consecutive memory locations start at this address, and the address just
// above the last of those locations can optionally be written back to the base register.
//   T1  1100 0nnn rrrr rrrr                           always writes back
//   T2  1110 1000 10W0 nnnn 0M0r rrrr rrrr rrrr
// words[Rn ...] = R[list], Rn = Rn + 4 * count if writeback
// Flags: unchanged.
static void
CortexmStm(cortexm* Cpu, uint32_t Rn, uint32_t List, bool Writeback)
{
    uint32_t Address = CortexmReg(Cpu, Rn);
    CortexmStoreMultiple(Cpu, Rn, Address, List, Writeback, Address + 4 * CortexmCount(List));
}

// STMDB, STMFD
// Store Multiple Decrement Before stores multiple registers to consecutive memory locations
// using an address from a base register. The consecutive memory locations end just below this
// address, and the address of the first of those locations can optionally be written back to the
// base register.
//   T1  1110 1001 00W0 nnnn 0M0r rrrr rrrr rrrr
// words[Rn - 4 * count ...] = R[list], Rn = Rn - 4 * count if writeback
// Flags: unchanged.
static void
CortexmStmdb(cortexm* Cpu, uint32_t Rn, uint32_t List, bool Writeback)
{
    uint32_t Address = CortexmReg(Cpu, Rn) - 4 * CortexmCount(List);
    CortexmStoreMultiple(Cpu, Rn, Address, List, Writeback, Address);
}

// PUSH
// Push Multiple Registers stores multiple registers to the stack, storing to consecutive memory
// locations ending just below the address in SP, and updates SP to point to the start of the
// stored data. It is STMDB SP!, <registers>.
//   T1  1011 010M rrrr rrrr                           M = LR
//   T2  1110 1001 0010 1101 0M0r rrrr rrrr rrrr
// SP = SP - 4 * count, words[SP ...] = R[list]
// Flags: unchanged.
static void
CortexmPush(cortexm* Cpu, uint32_t List)
{
    CortexmStmdb(Cpu, 13, List, true);
}

// POP
// Pop Multiple Registers loads multiple registers from the stack, loading from consecutive
// memory locations starting at the address in SP, and updates SP to point just above the loaded
// data. It is LDM SP!, <registers>. A pop of the PC branches like BX.
//   T1  1011 110P rrrr rrrr                           P = PC
//   T2  1110 1000 1011 1101 PM0r rrrr rrrr rrrr
// R[list] = words[SP ...], SP = SP + 4 * count
// Flags: unchanged, except an exception return restores them from the stacked xPSR.
static void
CortexmPop(cortexm* Cpu, uint32_t List)
{
    CortexmLdm(Cpu, 13, List, true);
}

// LDREX, LDREXB, LDREXH, LDAEX, LDAEXB, LDAEXH
// Load Register Exclusive calculates an address from a base register value and an immediate
// offset, loads a word, byte or halfword from memory, writes it to a register and marks the
// address for exclusive access in the local monitor. The LDAEX forms also have load-acquire
// semantics.
//   LDREX   1110 1000 0101 nnnn tttt 1111 iiii iiii   [Rn, #imm8 * 4]
//   LDREXB  1110 1000 1101 nnnn tttt 1111 0100 1111
//   LDREXH  1110 1000 1101 nnnn tttt 1111 0101 1111
//   LDAEXB  1110 1000 1101 nnnn tttt 1111 1100 1111
//   LDAEXH  1110 1000 1101 nnnn tttt 1111 1101 1111
//   LDAEX   1110 1000 1101 nnnn tttt 1111 1110 1111
// Rt = ZeroExtend(memory[address]), local monitor = exclusive
// Flags: unchanged.
static void
CortexmLdrex(cortexm* Cpu, uint32_t Rt, uint32_t Address, uint32_t Size)
{
    CortexmSetLoaded(Cpu, Rt, CortexmLoad(Cpu, Address, Size));
    Cpu->Exclusive = true;
}

// STREX, STREXB, STREXH, STLEX, STLEXB, STLEXH
// Store Register Exclusive calculates an address from a base register value and an immediate
// offset, and stores a word, byte or halfword from a register to memory if the executing
// processor has exclusive access to the memory addressed. The STLEX forms also have
// store-release semantics.
//   STREX   1110 1000 0100 nnnn tttt dddd iiii iiii   [Rn, #imm8 * 4]
//   STREXB  1110 1000 1100 nnnn tttt 1111 0100 dddd
//   STREXH  1110 1000 1100 nnnn tttt 1111 0101 dddd
//   STLEXB  1110 1000 1100 nnnn tttt 1111 1100 dddd
//   STLEXH  1110 1000 1100 nnnn tttt 1111 1101 dddd
//   STLEX   1110 1000 1100 nnnn tttt 1111 1110 dddd
// if exclusive: memory[address] = Rt, Rd = 0; else Rd = 1; local monitor = open
// Flags: unchanged.
static void
CortexmStrex(cortexm* Cpu, uint32_t Rd, uint32_t Rt, uint32_t Address, uint32_t Size)
{
    if (Cpu->Exclusive)
        CortexmStore(Cpu, Address, Cpu->R[Rt], Size);

    Cpu->R[Rd]     = !Cpu->Exclusive;
    Cpu->Exclusive = false;
}

// LDA, LDAB, LDAH
// Load-Acquire loads a word, byte or halfword from memory and writes it to a register. The
// instruction also has memory ordering semantics.
//   LDAB    1110 1000 1101 nnnn tttt 1111 1000 1111
//   LDAH    1110 1000 1101 nnnn tttt 1111 1001 1111
//   LDA     1110 1000 1101 nnnn tttt 1111 1010 1111
// Rt = ZeroExtend(memory[Rn])
// Flags: unchanged.
static void
CortexmLda(cortexm* Cpu, uint32_t Rt, uint32_t Address, uint32_t Size)
{
    CortexmSetLoaded(Cpu, Rt, CortexmLoad(Cpu, Address, Size));
}

// STL, STLB, STLH
// Store-Release stores a word, byte or halfword from a register to memory. The instruction also
// has memory ordering semantics.
//   STLB    1110 1000 1100 nnnn tttt 1111 1000 1111
//   STLH    1110 1000 1100 nnnn tttt 1111 1001 1111
//   STL     1110 1000 1100 nnnn tttt 1111 1010 1111
// memory[Rn] = Rt
// Flags: unchanged.
static void
CortexmStl(cortexm* Cpu, uint32_t Rt, uint32_t Address, uint32_t Size)
{
    CortexmStore(Cpu, Address, Cpu->R[Rt], Size);
}

// CLREX
// Clear Exclusive clears the local record of the executing processor that an address has had a
// request for an exclusive access.
//   T1  1111 0011 1011 1111 1000 1111 0010 1111
// local monitor = open
// Flags: unchanged.
static void
CortexmClrex(cortexm* Cpu)
{
    Cpu->Exclusive = false;
}

// DMB
// Data Memory Barrier acts as a memory barrier. It ensures that all explicit memory accesses
// that appear in program order before the DMB instruction are observed before any explicit
// memory accesses that appear in program order after the DMB instruction.
//   T1  1111 0011 1011 1111 1000 1111 0101 oooo
// Flags: unchanged.
static void
CortexmDmb(cortexm* Cpu)
{
}

// DSB
// Data Synchronization Barrier acts as a special kind of memory barrier. No instruction in
// program order after this instruction can execute until this instruction completes.
//   T1  1111 0011 1011 1111 1000 1111 0100 oooo
// Flags: unchanged.
static void
CortexmDsb(cortexm* Cpu)
{
}

// ISB
// Instruction Synchronization Barrier flushes the pipeline in the processor, so that all
// instructions following the ISB are fetched from cache or memory, after the instruction has
// been completed.
//   T1  1111 0011 1011 1111 1000 1111 0110 oooo
// Flags: unchanged.
static void
CortexmIsb(cortexm* Cpu)
{
    CortexmFlush(Cpu, Cpu->NextPc, 0);
}

// MRS
// Move to Register from Special register moves the value from the selected special-purpose
// register into a general-purpose register.
//   T1  1111 0011 1110 1111 1000 dddd ssss ssss       SYSm: 0-7 xPSR views, 8 MSP, 9 PSP,
//                                                     10 MSPLIM, 11 PSPLIM, 16 PRIMASK,
//                                                     17-18 BASEPRI, 19 FAULTMASK, 20 CONTROL
// Rd = special register
// Flags: unchanged.
static void
CortexmMrs(cortexm* Cpu, uint32_t Rd, uint32_t Sysm)
{
    Cpu->R[Rd] = CortexmSpecialRead(Cpu, Sysm);
}

// MSR
// Move to Special register from Register moves the value of a general-purpose register to the
// specified special-purpose register.
//   T1  1111 0011 1000 nnnn 1000 mm00 ssss ssss       mask<1> = NZCVQ, mask<0> = GE for APSR
// special register = Rn
// Flags: APSR writes set N, Z, C, V, Q (mask<1>) and GE (mask<0>) from Rn<31:27> and Rn<19:16>.
static void
CortexmMsr(cortexm* Cpu, uint32_t Sysm, uint32_t Mask, uint32_t N)
{
    CortexmSpecialWrite(Cpu, Sysm, Mask, N);
}

// CPS
// Change Processor State changes one or more of the PRIMASK and FAULTMASK special-purpose
// register values.
//   T1  1011 0110 011m 00if                           m = 1 disables (CPSID), m = 0 enables (CPSIE)
// PRIMASK = m if i, FAULTMASK = m if f
// Flags: unchanged.
static void
CortexmCps(cortexm* Cpu, uint32_t Disable, bool I, bool F)
{
    if (I)
        Cpu->Primask = Disable;

    if (F)
        Cpu->Faultmask = Disable;
}

// BKPT
// Breakpoint causes a DebugMonitor exception or a debug halt to occur depending on the
// configuration of the debug support. BKPT 0xAB is the semihosting call: R0 = operation,
// R1 = parameter block.
//   T1  1011 1110 iiii iiii
// Flags: unchanged.
static void
CortexmBkpt(cortexm* Cpu, uint32_t Imm8)
{
    if (Imm8 == 0xAB) {
        CortexmSemihost(Cpu);
    } else {
        CortexmHalt(Cpu, "breakpoint %02x", Imm8);
    }
}

// UDF
// Permanently Undefined generates an Undefined Instruction UsageFault exception.
//   T1  1101 1110 iiii iiii
//   T2  1111 0111 1111 iiii 1010 iiii iiii iiii
// Flags: unchanged.
static void
CortexmUdf(cortexm* Cpu, uint32_t Imm)
{
    CortexmHalt(Cpu, "udf %x", Imm);
}

// SVC
// Supervisor Call generates a supervisor call. Use it as a call to an operating system to provide
// a service. The SVCall exception must have a higher priority than the current execution
// priority, otherwise it escalates to HardFault.
//   T1  1101 1111 iiii iiii
// pends SVCall
// Flags: unchanged.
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

// NOP
// No Operation does nothing. This instruction can be used for instruction alignment purposes.
//   T1  1011 1111 0000 0000
//   T2  1111 0011 1010 1111 1000 0000 0000 0000
// Flags: unchanged.
static void
CortexmNop(cortexm* Cpu)
{
}

// YIELD
// Yield is a hint instruction. It enables software with a multithreading capability to indicate
// to the hardware that it is performing a task, for example a spinlock, that could be swapped
// out to improve overall system performance.
//   T1  1011 1111 0001 0000
//   T2  1111 0011 1010 1111 1000 0000 0000 0001
// Flags: unchanged.
static void
CortexmYield(cortexm* Cpu)
{
}

// WFE
// Wait For Event is a hint instruction. If the Event Register is clear, it suspends execution in
// the lowest power state available consistent with a fast wakeup without the need for software
// restoration, until a reset, exception or other event occurs. The emulator treats it as NOP.
//   T1  1011 1111 0010 0000
//   T2  1111 0011 1010 1111 1000 0000 0000 0010
// Flags: unchanged.
static void
CortexmWfe(cortexm* Cpu)
{
}

// WFI
// Wait For Interrupt is a hint instruction. It suspends execution, in the lowest power state
// available consistent with a fast wakeup without the need for software restoration, until a
// reset, asynchronous exception or other event occurs.
//   T1  1011 1111 0011 0000
//   T2  1111 0011 1010 1111 1000 0000 0000 0011
// Flags: unchanged.
static void
CortexmWfi(cortexm* Cpu)
{
    Cpu->Sleeping = true;
}

// SEV
// Send Event is a hint instruction. It causes an event to be signaled to all CPUs within the
// multiprocessor system.
//   T1  1011 1111 0100 0000
//   T2  1111 0011 1010 1111 1000 0000 0000 0100
// Flags: unchanged.
static void
CortexmSev(cortexm* Cpu)
{
}
