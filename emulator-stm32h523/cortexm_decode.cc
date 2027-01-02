static void
CortexmHint(cortexm* Cpu, uint32_t Hint)
{
    switch (Hint) {
        case 0: {
            CortexmNop(Cpu);
        } break;

        case 1: {
            CortexmYield(Cpu);
        } break;

        case 2: {
            CortexmWfe(Cpu);
        } break;

        case 3: {
            CortexmWfi(Cpu);
        } break;

        case 4: {
            CortexmSev(Cpu);
        } break;

        default: {
            CortexmHalt(Cpu, "unknown hint %u", Hint);
        } break;
    }
}

static void
CortexmDecodeSpecialData(cortexm* Cpu, uint32_t Hw)
{
    uint32_t Rdn = (Hw & 7) | ((Hw >> 4) & 8);
    uint32_t Rm = (Hw >> 3) & 15;

    switch ((Hw >> 8) & 3) {
        case 0: {
            CortexmAdd(Cpu, Rdn, CortexmGet(Cpu, Rdn), CortexmGet(Cpu, Rm), false);
        } break;

        case 1: {
            CortexmCmp(Cpu, CortexmGet(Cpu, Rdn), CortexmGet(Cpu, Rm));
        } break;

        case 2: {
            CortexmMov(Cpu, Rdn, CortexmGet(Cpu, Rm), Cpu->C, false);
        } break;

        default: {
            if (Hw & 0x80) {
                CortexmBlx(Cpu, CortexmGet(Cpu, Rm));
            } else {
                CortexmBx(Cpu, CortexmGet(Cpu, Rm));
            }
        } break;
    }
}

static void
CortexmDecodeDataProcessing16(cortexm* Cpu, uint32_t Hw, bool S)
{
    uint32_t Rdn = Hw & 7;
    uint32_t Rm = (Hw >> 3) & 7;
    uint32_t Op = (Hw >> 6) & 15;
    uint32_t A = Op == 0x9 || Op == 0xF ? 0 : CortexmReg(Cpu, Rdn);
    uint32_t B = CortexmReg(Cpu, Rm);

    switch (Op) {
        case 0x0: {
            CortexmAnd(Cpu, Rdn, A, B, Cpu->C, S);
        } break;

        case 0x1: {
            CortexmEor(Cpu, Rdn, A, B, Cpu->C, S);
        } break;

        case 0x2: {
            CortexmLsl(Cpu, Rdn, A, B & 0xFF, S);
        } break;

        case 0x3: {
            CortexmLsr(Cpu, Rdn, A, B & 0xFF, S);
        } break;

        case 0x4: {
            CortexmAsr(Cpu, Rdn, A, B & 0xFF, S);
        } break;

        case 0x5: {
            CortexmAdc(Cpu, Rdn, A, B, S);
        } break;

        case 0x6: {
            CortexmSbc(Cpu, Rdn, A, B, S);
        } break;

        case 0x7: {
            CortexmRor(Cpu, Rdn, A, B & 0xFF, S);
        } break;

        case 0x8: {
            CortexmTst(Cpu, A, B, Cpu->C);
        } break;

        case 0x9: {
            CortexmRsb(Cpu, Rdn, B, 0, S);
        } break;

        case 0xA: {
            CortexmCmp(Cpu, A, B);
        } break;

        case 0xB: {
            CortexmCmn(Cpu, A, B);
        } break;

        case 0xC: {
            CortexmOrr(Cpu, Rdn, A, B, Cpu->C, S);
        } break;

        case 0xD: {
            CortexmMul(Cpu, Rdn, B, A, S);
        } break;

        case 0xE: {
            CortexmBic(Cpu, Rdn, A, B, Cpu->C, S);
        } break;

        default: {
            CortexmMvn(Cpu, Rdn, B, Cpu->C, S);
        } break;
    }
}

static void
CortexmDecodeLoadStoreRegister16(cortexm* Cpu, uint32_t Hw)
{
    uint32_t Rt = Hw & 7;
    uint32_t Address = CortexmReg(Cpu, (Hw >> 3) & 7) + CortexmReg(Cpu, (Hw >> 6) & 7);

    switch ((Hw >> 9) & 7) {
        case 0: {
            CortexmStr(Cpu, Rt, Address);
        } break;

        case 1: {
            CortexmStrh(Cpu, Rt, Address);
        } break;

        case 2: {
            CortexmStrb(Cpu, Rt, Address);
        } break;

        case 3: {
            CortexmLdrsb(Cpu, Rt, Address);
        } break;

        case 4: {
            CortexmLdr(Cpu, Rt, Address);
        } break;

        case 5: {
            CortexmLdrh(Cpu, Rt, Address);
        } break;

        case 6: {
            CortexmLdrb(Cpu, Rt, Address);
        } break;

        default: {
            CortexmLdrsh(Cpu, Rt, Address);
        } break;
    }
}

static void
CortexmDecodeMisc16(cortexm* Cpu, uint32_t Hw)
{
    uint32_t Rd = Hw & 7;
    uint32_t Rm = (Hw >> 3) & 7;
    uint32_t Imm8 = Hw & 0xFF;

    switch ((Hw >> 8) & 15) {
        case 0x0: {
            uint32_t Offset = (Hw & 0x7F) * 4;

            if (Hw & 0x80) {
                CortexmSub(Cpu, 13, CortexmReg(Cpu, 13), Offset, false);
            } else {
                CortexmAdd(Cpu, 13, CortexmReg(Cpu, 13), Offset, false);
            }
        } break;

        case 0x1:
        case 0x3:
        case 0x9:
        case 0xB: {
            uint32_t Offset = ((Hw >> 9) & 1) << 6 | ((Hw >> 3) & 31) << 1;
            CortexmCbz(Cpu, CortexmReg(Cpu, Rd), Offset, (Hw >> 11) & 1);
        } break;

        case 0x2: {
            switch ((Hw >> 6) & 3) {
                case 0: {
                    CortexmSxth(Cpu, Rd, 0, CortexmReg(Cpu, Rm));
                } break;

                case 1: {
                    CortexmSxtb(Cpu, Rd, 0, CortexmReg(Cpu, Rm));
                } break;

                case 2: {
                    CortexmUxth(Cpu, Rd, 0, CortexmReg(Cpu, Rm));
                } break;

                default: {
                    CortexmUxtb(Cpu, Rd, 0, CortexmReg(Cpu, Rm));
                } break;
            }
        } break;

        case 0x4:
        case 0x5: {
            CortexmPush(Cpu, Imm8 | ((Hw >> 8) & 1) << 14);
        } break;

        case 0x6: {
            if ((Hw & 0xFFE8) != 0xB660) {
                CortexmHalt(Cpu, "unknown instruction %04x", Hw);
                break;
            }

            CortexmCps(Cpu, (Hw >> 4) & 1, Hw & 2, Hw & 1);
        } break;

        case 0xA: {
            switch ((Hw >> 6) & 3) {
                case 0: {
                    CortexmRev(Cpu, Rd, CortexmReg(Cpu, Rm));
                } break;

                case 1: {
                    CortexmRev16(Cpu, Rd, CortexmReg(Cpu, Rm));
                } break;

                case 3: {
                    CortexmRevsh(Cpu, Rd, CortexmReg(Cpu, Rm));
                } break;

                default: {
                    CortexmHalt(Cpu, "unknown instruction %04x", Hw);
                } break;
            }
        } break;

        case 0xC:
        case 0xD: {
            CortexmPop(Cpu, Imm8 | ((Hw >> 8) & 1) << 15);
        } break;

        case 0xE: {
            CortexmBkpt(Cpu, Imm8);
        } break;

        case 0xF: {
            if (Hw & 0xF) {
                CortexmIt(Cpu, Imm8);
            } else {
                CortexmHint(Cpu, Imm8 >> 4);
            }
        } break;

        default: {
            CortexmHalt(Cpu, "unknown instruction %04x", Hw);
        } break;
    }
}

static void
CortexmExecute16(cortexm* Cpu, uint32_t Hw)
{
    bool S = !Cpu->InIt;
    uint32_t Rd = Hw & 7;
    uint32_t Rn = (Hw >> 3) & 7;
    uint32_t Rm = (Hw >> 6) & 7;
    uint32_t Rt8 = (Hw >> 8) & 7;
    uint32_t Imm8 = Hw & 0xFF;
    uint32_t Imm5 = (Hw >> 6) & 31;

    switch (Hw >> 11) {
        case 0:
        case 1:
        case 2: {
            uint32_t Amount = 0;
            uint32_t Type = CortexmImmShiftType(Hw >> 11, Imm5, &Amount);

            if (Type == CORTEXM_LSL) {
                CortexmLsl(Cpu, Rd, CortexmReg(Cpu, Rn), Amount, S);
            } else if (Type == CORTEXM_LSR) {
                CortexmLsr(Cpu, Rd, CortexmReg(Cpu, Rn), Amount, S);
            } else {
                CortexmAsr(Cpu, Rd, CortexmReg(Cpu, Rn), Amount, S);
            }
        } break;

        case 3: {
            uint32_t Operand = (Hw & 0x400) ? Rm : CortexmReg(Cpu, Rm);

            if (Hw & 0x200) {
                CortexmSub(Cpu, Rd, CortexmReg(Cpu, Rn), Operand, S);
            } else {
                CortexmAdd(Cpu, Rd, CortexmReg(Cpu, Rn), Operand, S);
            }
        } break;

        case 4: {
            CortexmMov(Cpu, Rt8, Imm8, Cpu->C, S);
        } break;

        case 5: {
            CortexmCmp(Cpu, CortexmReg(Cpu, Rt8), Imm8);
        } break;

        case 6: {
            CortexmAdd(Cpu, Rt8, CortexmReg(Cpu, Rt8), Imm8, S);
        } break;

        case 7: {
            CortexmSub(Cpu, Rt8, CortexmReg(Cpu, Rt8), Imm8, S);
        } break;

        case 8: {
            if (Hw & 0x400) {
                CortexmDecodeSpecialData(Cpu, Hw);
            } else {
                CortexmDecodeDataProcessing16(Cpu, Hw, S);
            }
        } break;

        case 9: {
            CortexmLdr(Cpu, Rt8, CortexmLiteralBase(Cpu) + Imm8 * 4);
        } break;

        case 10:
        case 11: {
            CortexmDecodeLoadStoreRegister16(Cpu, Hw);
        } break;

        case 12: {
            CortexmStr(Cpu, Rd, CortexmReg(Cpu, Rn) + Imm5 * 4);
        } break;

        case 13: {
            CortexmLdr(Cpu, Rd, CortexmReg(Cpu, Rn) + Imm5 * 4);
        } break;

        case 14: {
            CortexmStrb(Cpu, Rd, CortexmReg(Cpu, Rn) + Imm5);
        } break;

        case 15: {
            CortexmLdrb(Cpu, Rd, CortexmReg(Cpu, Rn) + Imm5);
        } break;

        case 16: {
            CortexmStrh(Cpu, Rd, CortexmReg(Cpu, Rn) + Imm5 * 2);
        } break;

        case 17: {
            CortexmLdrh(Cpu, Rd, CortexmReg(Cpu, Rn) + Imm5 * 2);
        } break;

        case 18: {
            CortexmStr(Cpu, Rt8, CortexmReg(Cpu, 13) + Imm8 * 4);
        } break;

        case 19: {
            CortexmLdr(Cpu, Rt8, CortexmReg(Cpu, 13) + Imm8 * 4);
        } break;

        case 20: {
            CortexmAdr(Cpu, Rt8, Imm8 * 4, true);
        } break;

        case 21: {
            CortexmAdd(Cpu, Rt8, CortexmReg(Cpu, 13), Imm8 * 4, false);
        } break;

        case 22:
        case 23: {
            CortexmDecodeMisc16(Cpu, Hw);
        } break;

        case 24: {
            CortexmStm(Cpu, Rt8, Imm8, true);
        } break;

        case 25: {
            CortexmLdm(Cpu, Rt8, Imm8, true);
        } break;

        case 26:
        case 27: {
            uint32_t Condition = (Hw >> 8) & 15;

            if (Condition == 14) {
                CortexmUdf(Cpu, Imm8);
            } else if (Condition == 15) {
                CortexmSvc(Cpu, Imm8);
            } else if (CortexmCondition(Cpu, Condition)) {
                CortexmB(Cpu, CortexmSignExtend(Imm8 << 1, 9));
            }
        } break;

        case 28: {
            CortexmB(Cpu, CortexmSignExtend((Hw & 0x7FF) << 1, 12));
        } break;

        default: {
            CortexmHalt(Cpu, "unknown instruction %04x", Hw);
        } break;
    }
}

static void
CortexmDataOp(cortexm* Cpu, uint32_t Op, bool S, uint32_t Rn, uint32_t Rd, uint32_t Operand, uint32_t Carry)
{
    uint32_t N = CortexmReg(Cpu, Rn);
    bool Test = Rd == 15 && S;

    switch (Op) {
        case 0x0: {
            if (Test) {
                CortexmTst(Cpu, N, Operand, Carry);
            } else {
                CortexmAnd(Cpu, Rd, N, Operand, Carry, S);
            }
        } break;

        case 0x1: {
            CortexmBic(Cpu, Rd, N, Operand, Carry, S);
        } break;

        case 0x2: {
            if (Rn == 15) {
                CortexmMov(Cpu, Rd, Operand, Carry, S);
            } else {
                CortexmOrr(Cpu, Rd, N, Operand, Carry, S);
            }
        } break;

        case 0x3: {
            if (Rn == 15) {
                CortexmMvn(Cpu, Rd, Operand, Carry, S);
            } else {
                CortexmOrn(Cpu, Rd, N, Operand, Carry, S);
            }
        } break;

        case 0x4: {
            if (Test) {
                CortexmTeq(Cpu, N, Operand, Carry);
            } else {
                CortexmEor(Cpu, Rd, N, Operand, Carry, S);
            }
        } break;

        case 0x8: {
            if (Test) {
                CortexmCmn(Cpu, N, Operand);
            } else {
                CortexmAdd(Cpu, Rd, N, Operand, S);
            }
        } break;

        case 0xA: {
            CortexmAdc(Cpu, Rd, N, Operand, S);
        } break;

        case 0xB: {
            CortexmSbc(Cpu, Rd, N, Operand, S);
        } break;

        case 0xD: {
            if (Test) {
                CortexmCmp(Cpu, N, Operand);
            } else {
                CortexmSub(Cpu, Rd, N, Operand, S);
            }
        } break;

        case 0xE: {
            CortexmRsb(Cpu, Rd, N, Operand, S);
        } break;

        default: {
            CortexmHalt(Cpu, "unknown data processing op %x", Op);
        } break;
    }
}

static void
CortexmShiftedRegister(cortexm* Cpu, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Op = (Hw1 >> 5) & 15;
    uint32_t Rn = Hw1 & 15;
    uint32_t Rd = (Hw2 >> 8) & 15;
    uint32_t Rm = Hw2 & 15;
    uint32_t Imm5 = ((Hw2 >> 12) & 7) << 2 | ((Hw2 >> 6) & 3);
    uint32_t Amount = 0;
    uint32_t Type = CortexmImmShiftType((Hw2 >> 4) & 3, Imm5, &Amount);
    uint32_t Carry = 0;
    uint32_t Operand = CortexmShift(CortexmReg(Cpu, Rm), Type, Amount, Cpu->C, &Carry);

    if (Op == 6) {
        CortexmPkh(Cpu, Rd, CortexmReg(Cpu, Rn), Operand, Hw2 & 0x20);
        return;
    }

    CortexmDataOp(Cpu, Op, (Hw1 >> 4) & 1, Rn, Rd, Operand, Carry);
}

static void
CortexmModifiedImmediate(cortexm* Cpu, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Imm12 = ((Hw1 >> 10) & 1) << 11 | ((Hw2 >> 12) & 7) << 8 | (Hw2 & 0xFF);
    uint32_t Carry = 0;
    uint32_t Operand = CortexmExpandImm(Imm12, Cpu->C, &Carry);

    CortexmDataOp(Cpu, (Hw1 >> 5) & 15, (Hw1 >> 4) & 1, Hw1 & 15, (Hw2 >> 8) & 15, Operand, Carry);
}

static void
CortexmPlainImmediate(cortexm* Cpu, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Rn = Hw1 & 15;
    uint32_t Rd = (Hw2 >> 8) & 15;
    uint32_t Imm12 = ((Hw1 >> 10) & 1) << 11 | ((Hw2 >> 12) & 7) << 8 | (Hw2 & 0xFF);
    uint32_t Lsb = ((Hw2 >> 12) & 7) << 2 | ((Hw2 >> 6) & 3);
    uint32_t Field = Hw2 & 31;

    switch ((Hw1 >> 4) & 31) {
        case 0x00: {
            if (Rn == 15) {
                CortexmAdr(Cpu, Rd, Imm12, true);
            } else {
                CortexmAdd(Cpu, Rd, CortexmReg(Cpu, Rn), Imm12, false);
            }
        } break;

        case 0x0A: {
            if (Rn == 15) {
                CortexmAdr(Cpu, Rd, Imm12, false);
            } else {
                CortexmSub(Cpu, Rd, CortexmReg(Cpu, Rn), Imm12, false);
            }
        } break;

        case 0x04: {
            CortexmMov(Cpu, Rd, Rn << 12 | Imm12, Cpu->C, false);
        } break;

        case 0x0C: {
            CortexmMovt(Cpu, Rd, Rn << 12 | Imm12);
        } break;

        case 0x10:
        case 0x12:
        case 0x18:
        case 0x1A: {
            bool Unsigned = Hw1 & 0x80;
            bool Asr = Hw1 & 0x20;

            if (Asr && !Lsb) {
                CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
                break;
            }

            int64_t Value = Asr ? (int64_t)((int32_t)CortexmReg(Cpu, Rn) >> Lsb) : (int64_t)(int32_t)(CortexmReg(Cpu, Rn) << Lsb);

            if (Unsigned) {
                CortexmUsat(Cpu, Rd, Value, Field);
            } else {
                CortexmSsat(Cpu, Rd, Value, Field + 1);
            }
        } break;

        case 0x14: {
            CortexmSbfx(Cpu, Rd, CortexmReg(Cpu, Rn), Lsb, Field + 1);
        } break;

        case 0x1C: {
            CortexmUbfx(Cpu, Rd, CortexmReg(Cpu, Rn), Lsb, Field + 1);
        } break;

        case 0x16: {
            if (Field < Lsb) {
                CortexmHalt(Cpu, "bfi with msb below lsb");
                break;
            }

            if (Rn == 15) {
                CortexmBfc(Cpu, Rd, Lsb, Field);
            } else {
                CortexmBfi(Cpu, Rd, CortexmReg(Cpu, Rn), Lsb, Field);
            }
        } break;

        default: {
            CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
        } break;
    }
}

static void
CortexmBarrier(cortexm* Cpu, uint32_t Hw1, uint32_t Hw2)
{
    switch ((Hw2 >> 4) & 15) {
        case 2: {
            CortexmClrex(Cpu);
        } break;

        case 4: {
            CortexmDsb(Cpu);
        } break;

        case 5: {
            CortexmDmb(Cpu);
        } break;

        case 6: {
            CortexmIsb(Cpu);
        } break;

        default: {
            CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
        } break;
    }
}

static void
CortexmBranchMisc(cortexm* Cpu, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Op = (Hw1 >> 4) & 0x7F;
    uint32_t Op1 = (Hw2 >> 12) & 7;
    uint32_t S = (Hw1 >> 10) & 1;
    uint32_t J1 = (Hw2 >> 13) & 1;
    uint32_t J2 = (Hw2 >> 11) & 1;

    if (Op1 & 1) {
        uint32_t I1 = !(J1 ^ S);
        uint32_t I2 = !(J2 ^ S);
        uint32_t Offset = CortexmSignExtend(S << 24 | I1 << 23 | I2 << 22 | (Hw1 & 0x3FF) << 12 | (Hw2 & 0x7FF) << 1, 25);

        if (Op1 & 4) {
            CortexmBl(Cpu, Offset);
        } else {
            CortexmB(Cpu, Offset);
        }

        return;
    }

    if (Op1 == 2 && Op == 0x7F) {
        CortexmUdf(Cpu, (Hw1 & 15) << 12 | (Hw2 & 0xFFF));
        return;
    }

    if (Op1 & 4) {
        CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
        return;
    }

    if ((Op & 0x38) != 0x38) {
        uint32_t Offset = S << 20 | J2 << 19 | J1 << 18 | (Hw1 & 0x3F) << 12 | (Hw2 & 0x7FF) << 1;
        if (CortexmCondition(Cpu, (Hw1 >> 6) & 15))
            CortexmB(Cpu, CortexmSignExtend(Offset, 21));
        return;
    }

    switch (Op) {
        case 0x38:
        case 0x39: {
            CortexmMsr(Cpu, Hw2 & 0xFF, (Hw2 >> 10) & 3, CortexmReg(Cpu, Hw1 & 15));
        } break;

        case 0x3A: {
            CortexmHint(Cpu, Hw2 & 0xFF);
        } break;

        case 0x3B: {
            CortexmBarrier(Cpu, Hw1, Hw2);
        } break;

        case 0x3E:
        case 0x3F: {
            CortexmMrs(Cpu, (Hw2 >> 8) & 15, Hw2 & 0xFF);
        } break;

        default: {
            CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
        } break;
    }
}

static void
CortexmMultiple32(cortexm* Cpu, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Op = (Hw1 >> 7) & 3;
    uint32_t Rn = Hw1 & 15;
    bool Writeback = Hw1 & 0x20;
    bool Load = Hw1 & 0x10;

    if (Op == 1 && Load) {
        CortexmLdm(Cpu, Rn, Hw2, Writeback);
    } else if (Op == 1) {
        CortexmStm(Cpu, Rn, Hw2, Writeback);
    } else if (Op == 2 && Load) {
        CortexmLdmdb(Cpu, Rn, Hw2, Writeback);
    } else if (Op == 2) {
        CortexmStmdb(Cpu, Rn, Hw2, Writeback);
    } else {
        CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
    }
}

static void
CortexmDual(cortexm* Cpu, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Rn = Hw1 & 15;
    uint32_t Rt = Hw2 >> 12;
    uint32_t Rt2 = (Hw2 >> 8) & 15;
    uint32_t Imm8 = Hw2 & 0xFF;
    bool P = Hw1 & 0x100;
    bool U = Hw1 & 0x80;
    bool W = Hw1 & 0x20;
    bool L = Hw1 & 0x10;

    if (P || W) {
        uint32_t Base = Rn == 15 ? CortexmLiteralBase(Cpu) : CortexmReg(Cpu, Rn);
        uint32_t Offset = U ? Base + Imm8 * 4 : Base - Imm8 * 4;
        uint32_t Address = P ? Offset : Base;

        if (L) {
            CortexmLdrd(Cpu, Rt, Rt2, Address);
        } else {
            CortexmStrd(Cpu, Rt, Rt2, Address);
        }

        if (W)
            Cpu->R[Rn] = Offset;
        return;
    }

    if (!U) {
        uint32_t Address = CortexmReg(Cpu, Rn) + Imm8 * 4;

        if (L) {
            CortexmLdrex(Cpu, Rt, Address, 4);
        } else {
            CortexmStrex(Cpu, Rt2, Rt, Address, 4);
        }

        return;
    }

    uint32_t Op3 = (Hw2 >> 4) & 15;
    uint32_t Address = CortexmReg(Cpu, Rn);
    uint32_t Size = 1u << (Op3 & 3);
    uint32_t Rd = Hw2 & 15;

    if (L && Op3 < 2) {
        CortexmTbb(Cpu, CortexmGet(Cpu, Rn), CortexmReg(Cpu, Rd), Op3);
        return;
    }

    if (Op3 < 4 || Op3 == 6 || Op3 == 7 || Op3 == 11 || Op3 == 15) {
        CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
        return;
    }

    bool Exclusive = Op3 == 4 || Op3 == 5 || Op3 >= 12;

    if (L && Exclusive) {
        CortexmLdrex(Cpu, Rt, Address, Size);
    } else if (L) {
        CortexmLda(Cpu, Rt, Address, Size);
    } else if (Exclusive) {
        CortexmStrex(Cpu, Rd, Rt, Address, Size);
    } else {
        CortexmStl(Cpu, Rt, Address, Size);
    }
}

static void
CortexmLoadStore32(cortexm* Cpu, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Rn = Hw1 & 15;
    uint32_t Rt = Hw2 >> 12;
    uint32_t Size = 1u << ((Hw1 >> 5) & 3);
    bool Load = Hw1 & 0x10;
    bool Signed = Hw1 & 0x100;
    bool Writeback = false;
    uint32_t Final = 0;
    uint32_t Address = 0;

    if (Size == 8 || (Signed && (Size == 4 || !Load)) || (!Load && Rn == 15)) {
        CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
        return;
    }

    if (Rn == 15) {
        uint32_t Imm12 = Hw2 & 0xFFF;
        Address = (Hw1 & 0x80) ? CortexmLiteralBase(Cpu) + Imm12 : CortexmLiteralBase(Cpu) - Imm12;
    } else if (Hw1 & 0x80) {
        Address = CortexmReg(Cpu, Rn) + (Hw2 & 0xFFF);
    } else if (Hw2 & 0x800) {
        uint32_t Imm8 = Hw2 & 0xFF;
        bool P = Hw2 & 0x400;
        bool U = Hw2 & 0x200;

        if (!P && !(Hw2 & 0x100)) {
            CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
            return;
        }

        Final = U ? CortexmReg(Cpu, Rn) + Imm8 : CortexmReg(Cpu, Rn) - Imm8;
        Address = P ? Final : CortexmReg(Cpu, Rn);
        Writeback = Hw2 & 0x100;
    } else if (!(Hw2 & 0xFC0)) {
        Address = CortexmReg(Cpu, Rn) + (CortexmReg(Cpu, Hw2 & 15) << ((Hw2 >> 4) & 3));
    } else {
        CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
        return;
    }

    if (Load && Rt == 15 && Size < 4)
        return;

    if (!Load && Size == 4) {
        CortexmStr(Cpu, Rt, Address);
    } else if (!Load && Size == 2) {
        CortexmStrh(Cpu, Rt, Address);
    } else if (!Load) {
        CortexmStrb(Cpu, Rt, Address);
    } else if (Size == 4) {
        CortexmLdr(Cpu, Rt, Address);
    } else if (Size == 2 && Signed) {
        CortexmLdrsh(Cpu, Rt, Address);
    } else if (Size == 2) {
        CortexmLdrh(Cpu, Rt, Address);
    } else if (Signed) {
        CortexmLdrsb(Cpu, Rt, Address);
    } else {
        CortexmLdrb(Cpu, Rt, Address);
    }

    if (Writeback)
        Cpu->R[Rn] = Final;
}

static void
CortexmDataRegister(cortexm* Cpu, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Op1 = (Hw1 >> 4) & 15;
    uint32_t Op2 = (Hw2 >> 4) & 15;
    uint32_t Rn = Hw1 & 15;
    uint32_t Rd = (Hw2 >> 8) & 15;
    uint32_t Rm = Hw2 & 15;

    if ((Hw2 & 0xF000) != 0xF000) {
        CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
        return;
    }

    if (Op1 < 8 && !Op2) {
        uint32_t Amount = CortexmReg(Cpu, Rm) & 0xFF;
        bool S = Op1 & 1;

        switch (Op1 >> 1) {
            case 0: {
                CortexmLsl(Cpu, Rd, CortexmReg(Cpu, Rn), Amount, S);
            } break;

            case 1: {
                CortexmLsr(Cpu, Rd, CortexmReg(Cpu, Rn), Amount, S);
            } break;

            case 2: {
                CortexmAsr(Cpu, Rd, CortexmReg(Cpu, Rn), Amount, S);
            } break;

            default: {
                CortexmRor(Cpu, Rd, CortexmReg(Cpu, Rn), Amount, S);
            } break;
        }

        return;
    }

    if (Op1 < 6 && (Op2 & 8)) {
        uint32_t Rotate = (Op2 & 3) * 8;
        uint32_t Value = Rotate ? CortexmReg(Cpu, Rm) >> Rotate | CortexmReg(Cpu, Rm) << (32 - Rotate) : CortexmReg(Cpu, Rm);
        uint32_t Add = Rn == 15 ? 0 : CortexmReg(Cpu, Rn);

        switch (Op1) {
            case 0: {
                CortexmSxth(Cpu, Rd, Add, Value);
            } break;

            case 1: {
                CortexmUxth(Cpu, Rd, Add, Value);
            } break;

            case 2: {
                CortexmSxtb16(Cpu, Rd, Add, Value);
            } break;

            case 3: {
                CortexmUxtb16(Cpu, Rd, Add, Value);
            } break;

            case 4: {
                CortexmSxtb(Cpu, Rd, Add, Value);
            } break;

            default: {
                CortexmUxtb(Cpu, Rd, Add, Value);
            } break;
        }

        return;
    }

    if ((Op1 & 12) == 8 && (Op2 & 12) == 8) {
        uint32_t M = CortexmReg(Cpu, Rm);
        uint32_t N = CortexmReg(Cpu, Rn);

        switch ((Op1 & 3) << 2 | (Op2 & 3)) {
            case 0: {
                CortexmQadd(Cpu, Rd, M, N);
            } break;

            case 1: {
                CortexmQdadd(Cpu, Rd, M, N);
            } break;

            case 2: {
                CortexmQsub(Cpu, Rd, M, N);
            } break;

            case 3: {
                CortexmQdsub(Cpu, Rd, M, N);
            } break;

            case 4: {
                CortexmRev(Cpu, Rd, M);
            } break;

            case 5: {
                CortexmRev16(Cpu, Rd, M);
            } break;

            case 6: {
                CortexmRbit(Cpu, Rd, M);
            } break;

            case 7: {
                CortexmRevsh(Cpu, Rd, M);
            } break;

            case 12: {
                CortexmClz(Cpu, Rd, M);
            } break;

            default: {
                CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
            } break;
        }

        return;
    }

    CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
}

static void
CortexmMultiply(cortexm* Cpu, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Op1 = (Hw1 >> 4) & 7;
    uint32_t Op2 = (Hw2 >> 4) & 3;
    uint32_t Ra = Hw2 >> 12;
    uint32_t Rd = (Hw2 >> 8) & 15;
    uint32_t N = CortexmReg(Cpu, Hw1 & 15);
    uint32_t M = CortexmReg(Cpu, Hw2 & 15);
    uint32_t A = Ra == 15 ? 0 : CortexmReg(Cpu, Ra);

    if (Op1 == 0 && Op2 == 0) {
        CortexmMla(Cpu, Rd, N, M, A);
    } else if (Op1 == 0 && Op2 == 1) {
        CortexmMls(Cpu, Rd, N, M, A);
    } else if (Op1 == 1) {
        CortexmSmla(Cpu, Rd, N, M, A, Op2 & 2, Op2 & 1);
    } else if (Op1 == 3 && !(Op2 & 2)) {
        CortexmSmlaw(Cpu, Rd, N, M, A, Op2 & 1);
    } else if (Op1 == 5 && !(Op2 & 2)) {
        CortexmSmmla(Cpu, Rd, N, M, A, Op2 & 1);
    } else if (Op1 == 6 && !(Op2 & 2)) {
        CortexmSmmls(Cpu, Rd, N, M, A, Op2 & 1);
    } else {
        CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
    }
}

static void
CortexmLongMultiply(cortexm* Cpu, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Op1 = (Hw1 >> 4) & 7;
    uint32_t Op2 = (Hw2 >> 4) & 15;
    uint32_t Lo = Hw2 >> 12;
    uint32_t Hi = (Hw2 >> 8) & 15;
    uint32_t N = CortexmReg(Cpu, Hw1 & 15);
    uint32_t M = CortexmReg(Cpu, Hw2 & 15);

    switch (Op1 << 4 | Op2) {
        case 0x00: {
            CortexmSmull(Cpu, Lo, Hi, N, M);
        } break;

        case 0x1F: {
            CortexmSdiv(Cpu, Hi, N, M);
        } break;

        case 0x20: {
            CortexmUmull(Cpu, Lo, Hi, N, M);
        } break;

        case 0x3F: {
            CortexmUdiv(Cpu, Hi, N, M);
        } break;

        case 0x40: {
            CortexmSmlal(Cpu, Lo, Hi, N, M);
        } break;

        case 0x60: {
            CortexmUmlal(Cpu, Lo, Hi, N, M);
        } break;

        case 0x66: {
            CortexmUmaal(Cpu, Lo, Hi, N, M);
        } break;

        default: {
            CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
        } break;
    }
}

static void
CortexmExecute32(cortexm* Cpu, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Op1 = (Hw1 >> 11) & 3;
    uint32_t Op2 = (Hw1 >> 4) & 0x7F;

    if (Op1 == 1 && !(Op2 & 0x64)) {
        CortexmMultiple32(Cpu, Hw1, Hw2);
    } else if (Op1 == 1 && (Op2 & 0x64) == 0x04) {
        CortexmDual(Cpu, Hw1, Hw2);
    } else if (Op1 == 1 && (Op2 & 0x60) == 0x20) {
        CortexmShiftedRegister(Cpu, Hw1, Hw2);
    } else if (Op1 == 2 && (Hw2 & 0x8000)) {
        CortexmBranchMisc(Cpu, Hw1, Hw2);
    } else if (Op1 == 2 && !(Op2 & 0x20)) {
        CortexmModifiedImmediate(Cpu, Hw1, Hw2);
    } else if (Op1 == 2) {
        CortexmPlainImmediate(Cpu, Hw1, Hw2);
    } else if (Op1 == 3 && !(Op2 & 0x60)) {
        CortexmLoadStore32(Cpu, Hw1, Hw2);
    } else if (Op1 == 3 && (Op2 & 0x70) == 0x20) {
        CortexmDataRegister(Cpu, Hw1, Hw2);
    } else if (Op1 == 3 && (Op2 & 0x78) == 0x30) {
        CortexmMultiply(Cpu, Hw1, Hw2);
    } else if (Op1 == 3 && (Op2 & 0x78) == 0x38) {
        CortexmLongMultiply(Cpu, Hw1, Hw2);
    } else {
        CortexmHalt(Cpu, "unknown instruction %04x %04x", Hw1, Hw2);
    }
}

static bool
CortexmTakeException(cortexm* Cpu)
{
    if (!Cpu->PendingCount)
        return false;

    int32_t Priority = 0;
    uint32_t Exception = CortexmPendingException(Cpu, &Priority);

    if (Exception && Priority < CortexmExecutionPriority(Cpu, false))
        Cpu->Sleeping = false;

    if (!Exception || Priority >= CortexmExecutionPriority(Cpu, true))
        return false;

    CortexmEnter(Cpu, Exception);
    return true;
}

static bool
CortexmMemory(uint32_t Hw1)
{
    uint32_t Top = Hw1 >> 11;

    if (Top >= 0x1D)
        return (Hw1 & 0xFE00) == 0xE800 || (Hw1 & 0xFE00) == 0xF800;

    return Top == 9 || (Top >= 10 && Top <= 19) || Top == 24 || Top == 25 || (Hw1 & 0xF600) == 0xB400;
}

static bool
CortexmPairs(uint32_t Hw, bool Flagged)
{
    if ((Hw & 0xFF00) == 0xBF00)
        return (Hw & 15) || Hw == 0xBF00;

    if ((Hw & 0xF800) == 0xE000)
        return true;

    return (Hw & 0xF000) == 0xD000 && ((Hw >> 8) & 15) < 14 && !Flagged;
}

static bool
CortexmFetched(cortexm* Cpu, uint32_t Address)
{
    uint32_t Word = Address & ~3u;

    return Word - Cpu->FetchBase < Cpu->FetchAddr - Cpu->FetchBase && Cpu->FetchReady[(Word >> 2) & 3] <= Cpu->Cycles;
}

static bool
CortexmIssue(cortexm* Cpu, bool Second, uint32_t* Hw1)
{
    uint32_t Pc = Cpu->R[15];
    uint32_t Word = Pc & ~3u;

    if (Word - Cpu->FetchBase > Cpu->FetchAddr - Cpu->FetchBase)
        CortexmFlush(Cpu, Pc, 0);

    Cpu->FetchBase = Word;
    Cpu->FetchSpan = Word;
    if (!CortexmFetched(Cpu, Pc))
        return false;

    *Hw1 = BusRead(Cpu, Pc, 2);
    bool Wide = (*Hw1 >> 11) >= 0x1D;
    Cpu->FetchSpan = (Pc + (Wide ? 2 : 0)) & ~3u;
    if (Wide && (Pc & 2) && !CortexmFetched(Cpu, Pc + 2))
        return false;

    return Second || Cpu->Cycles >= Cpu->Hold || CortexmMemory(*Hw1);
}

static void
CortexmFetchTick(cortexm* Cpu)
{
    if (Cpu->FetchAddr - Cpu->FetchSpan >= CORTEXM_QUEUE || Cpu->Cycles < Cpu->FetchHold)
        return;

    uint64_t Ready = BusFetch(Cpu->FetchAddr, Cpu->Cycles);
    if (!Ready)
        return;

    Cpu->FetchReady[(Cpu->FetchAddr >> 2) & 3] = Ready;
    Cpu->FetchAddr                            += 4;
}

static void
CortexmExecute(cortexm* Cpu, uint32_t Hw1)
{
    bool Second = Cpu->Paired;
    uint32_t Pc = Cpu->R[15];
    bool Wide = (Hw1 >> 11) >= 0x1D;
    uint32_t Hw2 = Wide ? BusRead(Cpu, Pc + 2, 2) : 0;
    uint32_t Size = Wide ? 4 : 2;
    uint32_t It = Cpu->It;

    Cpu->Paired   = false;
    Cpu->At       = Cpu->Cycles;
    Cpu->Jump     = 0;
    Cpu->Accessed = false;
    Cpu->Branched = false;
    Cpu->Flagged  = false;
    Cpu->NextPc   = Pc + Size;
    Cpu->InIt     = It & 15;

    if (Cpu->InIt)
        Cpu->It = (It & 7) ? (It & 0xE0) | ((It << 1) & 0x1F) : 0;

    if (!Cpu->InIt || CortexmCondition(Cpu, It >> 4)) {
        if (Wide) {
            CortexmExecute32(Cpu, Hw1, Hw2);
        } else {
            CortexmExecute16(Cpu, Hw1);
        }
    }

    uint64_t End = Cpu->Accessed ? Cpu->At : Cpu->At + 1;
    if (End > Cpu->Cycles + 1)
        Cpu->Stall += (uint32_t)(End - Cpu->Cycles - 1);

    if (Cpu->Branched || Cpu->NextPc != Pc + Size)
        CortexmFlush(Cpu, Cpu->NextPc, Cpu->Jump);

    if (Cpu->Halted)
        return;

    Cpu->R[15] = Cpu->NextPc;

    if (!Second && !Wide && !Cpu->Stall && !Cpu->Sleeping && !Cpu->Branched && Cpu->NextPc == Pc + 2)
        Cpu->Paired = CortexmPairs(BusRead(Cpu, Pc + 2, 2), Cpu->Flagged) && CortexmFetched(Cpu, Pc + 2);
}

static void
CortexmInstruction(cortexm* Cpu)
{
    if (!Cpu->Sleeping && !Cpu->Halted) {
        uint32_t Hw1 = 0;

        if (CortexmIssue(Cpu, Cpu->Paired, &Hw1)) {
            CortexmExecute(Cpu, Hw1);
        } else {
            Cpu->Paired = false;
        }

        return;
    }

    if (Cpu->Sleeping && !Cpu->PendingCount && !(Cpu->SystCsr & 1) && !BusBusy(Cpu))
        CortexmHalt(Cpu, "wfi with nothing left to wake it");
}

static void
CortexmTick(cortexm* Cpu)
{
    CortexmFetchTick(Cpu);
    ++Cpu->Cycles;
    CortexmSysTick(Cpu);
    BusTick(Cpu);
}

static void
CortexmStep(cortexm* Cpu)
{
    if (Cpu->Stall) {
        --Cpu->Stall;
    } else if (Cpu->Paired || !CortexmTakeException(Cpu)) {
        CortexmInstruction(Cpu);

        if (Cpu->Paired)
            return;
    }

    CortexmTick(Cpu);
}
