struct cortexm_disasm
{
    char     Text[64];
    uint32_t Target;
    bool     HasTarget;
};

static const char* CortexmRegisterNames[16]{"r0", "r1", "r2",  "r3",  "r4",  "r5", "r6", "r7",
                                            "r8", "r9", "r10", "r11", "r12", "sp", "lr", "pc"};
static const char* CortexmConditionNames[16]{"eq", "ne", "cs", "cc", "mi", "pl", "vs", "vc",
                                             "hi", "ls", "ge", "lt", "gt", "le", "",   ""};
static const char* CortexmShiftNames[5]{"lsl", "lsr", "asr", "ror", "rrx"};

static void
CortexmDisasmf(cortexm_disasm* Out, const char* Format, ...)
{
    va_list Args;
    va_start(Args, Format);
    vsnprintf(Out->Text, sizeof(Out->Text), Format, Args);
    va_end(Args);
}

static void
CortexmDisasmTarget(cortexm_disasm* Out, const char* Name, uint32_t Target)
{
    CortexmDisasmf(Out, "%s 0x%08x", Name, Target);
    Out->Target    = Target;
    Out->HasTarget = true;
}

static void
CortexmDisasmList(char* Out, uint32_t Size, uint32_t List)
{
    uint32_t Length = (uint32_t)snprintf(Out, Size, "{");

    for (uint32_t i = 0; i < 16 && Length < Size; ++i) {
        if (!((List >> i) & 1))
            continue;

        bool First = !(List & ((1u << i) - 1));
        Length += (uint32_t)snprintf(Out + Length, Size - Length, "%s%s", First ? "" : ", ", CortexmRegisterNames[i]);
    }

    if (Length < Size)
        snprintf(Out + Length, Size - Length, "}");
}

static void
CortexmDisasmShift(char* Out, uint32_t Size, uint32_t Type, uint32_t Amount)
{
    Out[0] = 0;

    if (Type == CORTEXM_RRX) {
        snprintf(Out, Size, ", rrx");
    } else if (Type != CORTEXM_LSL || Amount) {
        snprintf(Out, Size, ", %s #%u", CortexmShiftNames[Type], Amount);
    }
}

static void
CortexmDisasmUnknown16(cortexm_disasm* Out, uint32_t Hw)
{
    CortexmDisasmf(Out, ".short 0x%04x", Hw);
}

static void
CortexmDisasmUnknown32(cortexm_disasm* Out, uint32_t Hw1, uint32_t Hw2)
{
    CortexmDisasmf(Out, ".inst 0x%04x%04x", Hw1, Hw2);
}

static void
CortexmDisasmHint(cortexm_disasm* Out, uint32_t Hint, const char* Wide)
{
    const char* Names[5]{"nop", "yield", "wfe", "wfi", "sev"};

    if (Hint < 5) {
        CortexmDisasmf(Out, "%s%s", Names[Hint], Wide);
    } else {
        CortexmDisasmf(Out, "hint%s #%u", Wide, Hint);
    }
}

static void
CortexmDisasmIt(cortexm_disasm* Out, uint32_t Imm8)
{
    uint32_t First = Imm8 >> 4;
    uint32_t Mask = Imm8 & 15;
    char Pattern[4]{};
    uint32_t Count = 0;
    uint32_t Last = 0;

    while (!((Mask >> Last) & 1))
        ++Last;

    for (uint32_t bit = 3; bit > Last; --bit)
        Pattern[Count++] = ((Mask >> bit) & 1) == (First & 1) ? 't' : 'e';

    CortexmDisasmf(Out, "it%s %s", Pattern, CortexmConditionNames[First]);
}

static void
CortexmDisasmMisc16(cortexm_disasm* Out, uint32_t Pc, uint32_t Hw)
{
    const char* Rd = CortexmRegisterNames[Hw & 7];
    const char* Rm = CortexmRegisterNames[(Hw >> 3) & 7];
    uint32_t Imm8 = Hw & 0xFF;
    char List[96];

    switch ((Hw >> 8) & 15) {
        case 0x0: {
            CortexmDisasmf(Out, "%s sp, #%u", (Hw & 0x80) ? "sub" : "add", (Hw & 0x7F) * 4);
        } break;

        case 0x1:
        case 0x3:
        case 0x9:
        case 0xB: {
            uint32_t Offset = ((Hw >> 9) & 1) << 6 | ((Hw >> 3) & 31) << 1;
            CortexmDisasmf(Out, "%s %s, 0x%08x", (Hw & 0x800) ? "cbnz" : "cbz", Rd, Pc + 4 + Offset);
            Out->Target    = Pc + 4 + Offset;
            Out->HasTarget = true;
        } break;

        case 0x2: {
            const char* Names[4]{"sxth", "sxtb", "uxth", "uxtb"};
            CortexmDisasmf(Out, "%s %s, %s", Names[(Hw >> 6) & 3], Rd, Rm);
        } break;

        case 0x4:
        case 0x5: {
            CortexmDisasmList(List, sizeof(List), Imm8 | ((Hw >> 8) & 1) << 14);
            CortexmDisasmf(Out, "push %s", List);
        } break;

        case 0x6: {
            if ((Hw & 0xFFE8) != 0xB660) {
                CortexmDisasmUnknown16(Out, Hw);
                break;
            }

            CortexmDisasmf(Out, "cps%s %s%s", (Hw & 0x10) ? "id" : "ie", (Hw & 2) ? "i" : "", (Hw & 1) ? "f" : "");
        } break;

        case 0xA: {
            const char* Names[4]{"rev", "rev16", "", "revsh"};

            if (((Hw >> 6) & 3) == 2) {
                CortexmDisasmUnknown16(Out, Hw);
                break;
            }

            CortexmDisasmf(Out, "%s %s, %s", Names[(Hw >> 6) & 3], Rd, Rm);
        } break;

        case 0xC:
        case 0xD: {
            CortexmDisasmList(List, sizeof(List), Imm8 | ((Hw >> 8) & 1) << 15);
            CortexmDisasmf(Out, "pop %s", List);
        } break;

        case 0xE: {
            CortexmDisasmf(Out, "bkpt #0x%02x", Imm8);
        } break;

        case 0xF: {
            if (Hw & 0xF) {
                CortexmDisasmIt(Out, Imm8);
            } else {
                CortexmDisasmHint(Out, Imm8 >> 4, "");
            }
        } break;

        default: {
            CortexmDisasmUnknown16(Out, Hw);
        } break;
    }
}

static void
CortexmDisasm16(cortexm_disasm* Out, uint32_t Pc, uint32_t Hw)
{
    const char** R = CortexmRegisterNames;
    uint32_t Rd = Hw & 7;
    uint32_t Rn = (Hw >> 3) & 7;
    uint32_t Rm = (Hw >> 6) & 7;
    uint32_t Rt8 = (Hw >> 8) & 7;
    uint32_t Imm8 = Hw & 0xFF;
    uint32_t Imm5 = (Hw >> 6) & 31;
    char List[96];

    switch (Hw >> 11) {
        case 0:
        case 1:
        case 2: {
            uint32_t Amount = 0;
            uint32_t Type = CortexmImmShiftType(Hw >> 11, Imm5, &Amount);

            if (Type == CORTEXM_LSL && !Amount) {
                CortexmDisasmf(Out, "movs %s, %s", R[Rd], R[Rn]);
            } else {
                CortexmDisasmf(Out, "%ss %s, %s, #%u", CortexmShiftNames[Type], R[Rd], R[Rn], Amount);
            }
        } break;

        case 3: {
            const char* Name = (Hw & 0x200) ? "subs" : "adds";

            if (Hw & 0x400) {
                CortexmDisasmf(Out, "%s %s, %s, #%u", Name, R[Rd], R[Rn], Rm);
            } else {
                CortexmDisasmf(Out, "%s %s, %s, %s", Name, R[Rd], R[Rn], R[Rm]);
            }
        } break;

        case 4:
        case 5:
        case 6:
        case 7: {
            const char* Names[4]{"movs", "cmp", "adds", "subs"};
            CortexmDisasmf(Out, "%s %s, #%u", Names[(Hw >> 11) & 3], R[Rt8], Imm8);
        } break;

        case 8: {
            if (Hw & 0x400) {
                uint32_t Rdn = (Hw & 7) | ((Hw >> 4) & 8);
                uint32_t Rs = (Hw >> 3) & 15;
                const char* Names[3]{"add", "cmp", "mov"};

                if (((Hw >> 8) & 3) == 3) {
                    CortexmDisasmf(Out, "%s %s", (Hw & 0x80) ? "blx" : "bx", R[Rs]);
                } else {
                    CortexmDisasmf(Out, "%s %s, %s", Names[(Hw >> 8) & 3], R[Rdn], R[Rs]);
                }

                break;
            }

            const char* Names[16]{"ands", "eors", "lsls", "lsrs", "asrs", "adcs", "sbcs", "rors",
                                  "tst",  "rsbs", "cmp",  "cmn",  "orrs", "muls", "bics", "mvns"};
            uint32_t Op = (Hw >> 6) & 15;

            if (Op == 9) {
                CortexmDisasmf(Out, "rsbs %s, %s, #0", R[Rd], R[Rn]);
            } else if (Op == 13) {
                CortexmDisasmf(Out, "muls %s, %s, %s", R[Rd], R[Rn], R[Rd]);
            } else {
                CortexmDisasmf(Out, "%s %s, %s", Names[Op], R[Rd], R[Rn]);
            }
        } break;

        case 9: {
            uint32_t Target = ((Pc + 4) & ~3u) + Imm8 * 4;
            CortexmDisasmf(Out, "ldr %s, [pc, #%u]", R[Rt8], Imm8 * 4);
            Out->Target    = Target;
            Out->HasTarget = true;
        } break;

        case 10:
        case 11: {
            const char* Names[8]{"str", "strh", "strb", "ldrsb", "ldr", "ldrh", "ldrb", "ldrsh"};
            CortexmDisasmf(Out, "%s %s, [%s, %s]", Names[(Hw >> 9) & 7], R[Rd], R[Rn], R[Rm]);
        } break;

        case 12:
        case 13:
        case 14:
        case 15:
        case 16:
        case 17: {
            const char* Names[6]{"str", "ldr", "strb", "ldrb", "strh", "ldrh"};
            uint32_t Scale[6]{4, 4, 1, 1, 2, 2};
            uint32_t Op = (Hw >> 11) - 12;
            CortexmDisasmf(Out, "%s %s, [%s, #%u]", Names[Op], R[Rd], R[Rn], Imm5 * Scale[Op]);
        } break;

        case 18:
        case 19: {
            CortexmDisasmf(Out, "%s %s, [sp, #%u]", (Hw & 0x800) ? "ldr" : "str", R[Rt8], Imm8 * 4);
        } break;

        case 20: {
            char Name[8];
            snprintf(Name, sizeof(Name), "adr %s,", R[Rt8]);
            CortexmDisasmTarget(Out, Name, ((Pc + 4) & ~3u) + Imm8 * 4);
        } break;

        case 21: {
            CortexmDisasmf(Out, "add %s, sp, #%u", R[Rt8], Imm8 * 4);
        } break;

        case 22:
        case 23: {
            CortexmDisasmMisc16(Out, Pc, Hw);
        } break;

        case 24:
        case 25: {
            bool Load = Hw & 0x800;
            CortexmDisasmList(List, sizeof(List), Imm8);
            CortexmDisasmf(Out, "%s %s%s, %s", Load ? "ldmia" : "stmia", R[Rt8],
                           Load && ((Imm8 >> Rt8) & 1) ? "" : "!", List);
        } break;

        case 26:
        case 27: {
            uint32_t Condition = (Hw >> 8) & 15;

            if (Condition == 14) {
                CortexmDisasmf(Out, "udf #%u", Imm8);
            } else if (Condition == 15) {
                CortexmDisasmf(Out, "svc #%u", Imm8);
            } else {
                char Name[8];
                snprintf(Name, sizeof(Name), "b%s", CortexmConditionNames[Condition]);
                CortexmDisasmTarget(Out, Name, Pc + 4 + CortexmSignExtend(Imm8 << 1, 9));
            }
        } break;

        case 28: {
            CortexmDisasmTarget(Out, "b", Pc + 4 + CortexmSignExtend((Hw & 0x7FF) << 1, 12));
        } break;

        default: {
            CortexmDisasmUnknown16(Out, Hw);
        } break;
    }
}

static const char*
CortexmDisasmDataName(uint32_t Op, uint32_t Rn, uint32_t Rd, bool S, bool* Test, bool* Move)
{
    *Test = Rd == 15 && S;
    *Move = Rn == 15;

    switch (Op) {
        case 0x0: {
            return *Test ? "tst" : "and";
        } break;

        case 0x1: {
            *Test = false;
            return "bic";
        } break;

        case 0x2: {
            *Test = false;
            return *Move ? "mov" : "orr";
        } break;

        case 0x3: {
            *Test = false;
            return *Move ? "mvn" : "orn";
        } break;

        case 0x4: {
            return *Test ? "teq" : "eor";
        } break;

        case 0x8: {
            return *Test ? "cmn" : "add";
        } break;

        case 0xA: {
            *Test = false;
            return "adc";
        } break;

        case 0xB: {
            *Test = false;
            return "sbc";
        } break;

        case 0xD: {
            return *Test ? "cmp" : "sub";
        } break;

        case 0xE: {
            *Test = false;
            return "rsb";
        } break;
    }

    return nullptr;
}

static void
CortexmDisasmData(cortexm_disasm* Out, uint32_t Op, bool S, uint32_t Rn, uint32_t Rd, char* Operand)
{
    const char** R = CortexmRegisterNames;
    bool Test = false;
    bool Move = false;
    const char* Name = CortexmDisasmDataName(Op, Rn, Rd, S, &Test, &Move);

    if (!Name) {
        CortexmDisasmf(Out, "?? data op %x", Op);
    } else if (Test) {
        CortexmDisasmf(Out, "%s.w %s, %s", Name, R[Rn], Operand);
    } else if (Move && (Op == 2 || Op == 3)) {
        CortexmDisasmf(Out, "%s%s.w %s, %s", Name, S ? "s" : "", R[Rd], Operand);
    } else {
        CortexmDisasmf(Out, "%s%s.w %s, %s, %s", Name, S ? "s" : "", R[Rd], R[Rn], Operand);
    }
}

static void
CortexmDisasmShiftedRegister(cortexm_disasm* Out, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Op = (Hw1 >> 5) & 15;
    uint32_t Rn = Hw1 & 15;
    uint32_t Rd = (Hw2 >> 8) & 15;
    uint32_t Rm = Hw2 & 15;
    uint32_t Imm5 = ((Hw2 >> 12) & 7) << 2 | ((Hw2 >> 6) & 3);
    uint32_t Amount = 0;
    uint32_t Type = CortexmImmShiftType((Hw2 >> 4) & 3, Imm5, &Amount);
    char Shift[16];
    char Operand[24];

    CortexmDisasmShift(Shift, sizeof(Shift), Type, Amount);
    snprintf(Operand, sizeof(Operand), "%s%s", CortexmRegisterNames[Rm], Shift);

    if (Op == 6) {
        CortexmDisasmf(Out, "%s %s, %s, %s", (Hw2 & 0x20) ? "pkhtb" : "pkhbt", CortexmRegisterNames[Rd],
                       CortexmRegisterNames[Rn], Operand);
        return;
    }

    if (Op == 2 && Rn == 15 && Shift[0]) {
        const char* S = (Hw1 & 0x10) ? "s" : "";

        if (Type == CORTEXM_RRX) {
            CortexmDisasmf(Out, "rrx%s.w %s, %s", S, CortexmRegisterNames[Rd], CortexmRegisterNames[Rm]);
        } else {
            CortexmDisasmf(Out, "%s%s.w %s, %s, #%u", CortexmShiftNames[Type], S, CortexmRegisterNames[Rd],
                           CortexmRegisterNames[Rm], Amount);
        }

        return;
    }

    CortexmDisasmData(Out, Op, (Hw1 >> 4) & 1, Rn, Rd, Operand);
}

static void
CortexmDisasmModifiedImmediate(cortexm_disasm* Out, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Imm12 = ((Hw1 >> 10) & 1) << 11 | ((Hw2 >> 12) & 7) << 8 | (Hw2 & 0xFF);
    uint32_t Carry = 0;
    uint32_t Value = CortexmExpandImm(Imm12, 0, &Carry);
    char Operand[16];

    if (Value < 256) {
        snprintf(Operand, sizeof(Operand), "#%u", Value);
    } else {
        snprintf(Operand, sizeof(Operand), "#0x%x", Value);
    }

    CortexmDisasmData(Out, (Hw1 >> 5) & 15, (Hw1 >> 4) & 1, Hw1 & 15, (Hw2 >> 8) & 15, Operand);
}

static void
CortexmDisasmPlainImmediate(cortexm_disasm* Out, uint32_t Pc, uint32_t Hw1, uint32_t Hw2)
{
    const char** R = CortexmRegisterNames;
    uint32_t Rn = Hw1 & 15;
    uint32_t Rd = (Hw2 >> 8) & 15;
    uint32_t Imm12 = ((Hw1 >> 10) & 1) << 11 | ((Hw2 >> 12) & 7) << 8 | (Hw2 & 0xFF);
    uint32_t Lsb = ((Hw2 >> 12) & 7) << 2 | ((Hw2 >> 6) & 3);
    uint32_t Field = Hw2 & 31;
    char Name[16];

    switch ((Hw1 >> 4) & 31) {
        case 0x00:
        case 0x0A: {
            bool Add = !(Hw1 & 0xA0);

            if (Rn == 15) {
                snprintf(Name, sizeof(Name), "adr.w %s,", R[Rd]);
                CortexmDisasmTarget(Out, Name, Add ? ((Pc + 4) & ~3u) + Imm12 : ((Pc + 4) & ~3u) - Imm12);
            } else {
                CortexmDisasmf(Out, "%s %s, %s, #%u", Add ? "addw" : "subw", R[Rd], R[Rn], Imm12);
            }
        } break;

        case 0x04: {
            CortexmDisasmf(Out, "movw %s, #0x%x", R[Rd], Rn << 12 | Imm12);
        } break;

        case 0x0C: {
            CortexmDisasmf(Out, "movt %s, #0x%x", R[Rd], Rn << 12 | Imm12);
        } break;

        case 0x10:
        case 0x12:
        case 0x18:
        case 0x1A: {
            bool Unsigned = Hw1 & 0x80;
            bool Asr = Hw1 & 0x20;
            char Shift[16]{};

            if (Lsb)
                snprintf(Shift, sizeof(Shift), ", %s #%u", Asr ? "asr" : "lsl", Lsb);

            CortexmDisasmf(Out, "%s %s, #%u, %s%s", Unsigned ? "usat" : "ssat", R[Rd], Unsigned ? Field : Field + 1, R[Rn],
                           Shift);
        } break;

        case 0x14:
        case 0x1C: {
            CortexmDisasmf(Out, "%s %s, %s, #%u, #%u", (Hw1 & 0x80) ? "ubfx" : "sbfx", R[Rd], R[Rn], Lsb, Field + 1);
        } break;

        case 0x16: {
            if (Rn == 15) {
                CortexmDisasmf(Out, "bfc %s, #%u, #%u", R[Rd], Lsb, Field + 1 - Lsb);
            } else {
                CortexmDisasmf(Out, "bfi %s, %s, #%u, #%u", R[Rd], R[Rn], Lsb, Field + 1 - Lsb);
            }
        } break;

        default: {
            CortexmDisasmUnknown32(Out, Hw1, Hw2);
        } break;
    }
}

static const char*
CortexmDisasmSpecial(uint32_t Sysm)
{
    switch (Sysm) {
        case 0: {
            return "apsr";
        } break;

        case 1: {
            return "iapsr";
        } break;

        case 2: {
            return "eapsr";
        } break;

        case 3: {
            return "xpsr";
        } break;

        case 5: {
            return "ipsr";
        } break;

        case 6: {
            return "epsr";
        } break;

        case 7: {
            return "iepsr";
        } break;

        case 8: {
            return "msp";
        } break;

        case 9: {
            return "psp";
        } break;

        case 10: {
            return "msplim";
        } break;

        case 11: {
            return "psplim";
        } break;

        case 16: {
            return "primask";
        } break;

        case 17: {
            return "basepri";
        } break;

        case 18: {
            return "basepri_max";
        } break;

        case 19: {
            return "faultmask";
        } break;

        case 20: {
            return "control";
        } break;
    }

    return "sysm?";
}

static void
CortexmDisasmBranchMisc(cortexm_disasm* Out, uint32_t Pc, uint32_t Hw1, uint32_t Hw2)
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
        CortexmDisasmTarget(Out, (Op1 & 4) ? "bl" : "b.w", Pc + 4 + Offset);
        return;
    }

    if (Op1 == 2 && Op == 0x7F) {
        CortexmDisasmf(Out, "udf.w #%u", (Hw1 & 15) << 12 | (Hw2 & 0xFFF));
        return;
    }

    if (Op1 & 4) {
        CortexmDisasmUnknown32(Out, Hw1, Hw2);
        return;
    }

    if ((Op & 0x38) != 0x38) {
        uint32_t Offset = S << 20 | J2 << 19 | J1 << 18 | (Hw1 & 0x3F) << 12 | (Hw2 & 0x7FF) << 1;
        char Name[8];
        snprintf(Name, sizeof(Name), "b%s.w", CortexmConditionNames[(Hw1 >> 6) & 15]);
        CortexmDisasmTarget(Out, Name, Pc + 4 + CortexmSignExtend(Offset, 21));
        return;
    }

    switch (Op) {
        case 0x38:
        case 0x39: {
            CortexmDisasmf(Out, "msr %s, %s", CortexmDisasmSpecial(Hw2 & 0xFF), CortexmRegisterNames[Hw1 & 15]);
        } break;

        case 0x3A: {
            CortexmDisasmHint(Out, Hw2 & 0xFF, ".w");
        } break;

        case 0x3B: {
            const char* Names[16]{"", "", "clrex", "", "dsb sy", "dmb sy", "isb sy", "", "", "", "", "", "", "", "", ""};
            const char* Name = Names[(Hw2 >> 4) & 15];

            if (*Name) {
                CortexmDisasmf(Out, "%s", Name);
            } else {
                CortexmDisasmUnknown32(Out, Hw1, Hw2);
            }
        } break;

        case 0x3E:
        case 0x3F: {
            CortexmDisasmf(Out, "mrs %s, %s", CortexmRegisterNames[(Hw2 >> 8) & 15], CortexmDisasmSpecial(Hw2 & 0xFF));
        } break;

        default: {
            CortexmDisasmUnknown32(Out, Hw1, Hw2);
        } break;
    }
}

static void
CortexmDisasmMultiple32(cortexm_disasm* Out, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Op = (Hw1 >> 7) & 3;
    uint32_t Rn = Hw1 & 15;
    bool Writeback = Hw1 & 0x20;
    bool Load = Hw1 & 0x10;
    char List[96];

    CortexmDisasmList(List, sizeof(List), Hw2);

    if (Op != 1 && Op != 2) {
        CortexmDisasmUnknown32(Out, Hw1, Hw2);
    } else if (Rn == 13 && Writeback && ((Op == 1 && Load) || (Op == 2 && !Load))) {
        CortexmDisasmf(Out, "%s.w %s", Load ? "pop" : "push", List);
    } else {
        const char* Names[4]{"", "stmia.w", "stmdb", ""};
        const char* LoadNames[4]{"", "ldmia.w", "ldmdb", ""};
        CortexmDisasmf(Out, "%s %s%s, %s", Load ? LoadNames[Op] : Names[Op], CortexmRegisterNames[Rn], Writeback ? "!" : "",
                       List);
    }
}

static void
CortexmDisasmDual(cortexm_disasm* Out, uint32_t Hw1, uint32_t Hw2)
{
    const char** R = CortexmRegisterNames;
    uint32_t Rn = Hw1 & 15;
    uint32_t Rt = Hw2 >> 12;
    uint32_t Rt2 = (Hw2 >> 8) & 15;
    uint32_t Imm8 = Hw2 & 0xFF;
    bool P = Hw1 & 0x100;
    bool U = Hw1 & 0x80;
    bool W = Hw1 & 0x20;
    bool L = Hw1 & 0x10;

    if (P || W) {
        const char* Name = L ? "ldrd" : "strd";
        const char* Sign = U ? "" : "-";

        if (P) {
            CortexmDisasmf(Out, "%s %s, %s, [%s, #%s%u]%s", Name, R[Rt], R[Rt2], R[Rn], Sign, Imm8 * 4, W ? "!" : "");
        } else {
            CortexmDisasmf(Out, "%s %s, %s, [%s], #%s%u", Name, R[Rt], R[Rt2], R[Rn], Sign, Imm8 * 4);
        }

        return;
    }

    if (!U) {
        if (L) {
            CortexmDisasmf(Out, "ldrex %s, [%s, #%u]", R[Rt], R[Rn], Imm8 * 4);
        } else {
            CortexmDisasmf(Out, "strex %s, %s, [%s, #%u]", R[Rt2], R[Rt], R[Rn], Imm8 * 4);
        }

        return;
    }

    uint32_t Op3 = (Hw2 >> 4) & 15;
    uint32_t Rd = Hw2 & 15;
    const char* Sizes[4]{"b", "h", "", ""};
    const char* Size = Sizes[Op3 & 3];

    if (L && Op3 < 2) {
        if (Op3) {
            CortexmDisasmf(Out, "tbh [%s, %s, lsl #1]", R[Rn], R[Rd]);
        } else {
            CortexmDisasmf(Out, "tbb [%s, %s]", R[Rn], R[Rd]);
        }

        return;
    }

    if (Op3 < 4 || Op3 == 6 || Op3 == 7 || Op3 == 11 || Op3 == 15) {
        CortexmDisasmUnknown32(Out, Hw1, Hw2);
        return;
    }

    bool Exclusive = Op3 == 4 || Op3 == 5 || Op3 >= 12;
    bool Acquire = Op3 >= 8;

    if (L && Exclusive) {
        CortexmDisasmf(Out, "%s%s %s, [%s]", Acquire ? "ldaex" : "ldrex", Size, R[Rt], R[Rn]);
    } else if (L) {
        CortexmDisasmf(Out, "lda%s %s, [%s]", Size, R[Rt], R[Rn]);
    } else if (Exclusive) {
        CortexmDisasmf(Out, "%s%s %s, %s, [%s]", Acquire ? "stlex" : "strex", Size, R[Rd], R[Rt], R[Rn]);
    } else {
        CortexmDisasmf(Out, "stl%s %s, [%s]", Size, R[Rt], R[Rn]);
    }
}

static void
CortexmDisasmLoadStore32(cortexm_disasm* Out, uint32_t Pc, uint32_t Hw1, uint32_t Hw2)
{
    const char** R = CortexmRegisterNames;
    uint32_t Rn = Hw1 & 15;
    uint32_t Rt = Hw2 >> 12;
    uint32_t SizeBits = (Hw1 >> 5) & 3;
    bool Load = Hw1 & 0x10;
    bool Signed = Hw1 & 0x100;
    const char* Stores[4]{"strb", "strh", "str", ""};
    const char* Loads[4]{"ldrb", "ldrh", "ldr", ""};
    const char* SignedLoads[4]{"ldrsb", "ldrsh", "", ""};
    const char* Name = !Load ? Stores[SizeBits] : (Signed ? SignedLoads[SizeBits] : Loads[SizeBits]);
    char Operand[40];

    if (!*Name || (!Load && Signed) || (!Load && Rn == 15)) {
        CortexmDisasmUnknown32(Out, Hw1, Hw2);
        return;
    }

    if (Load && Rt == 15 && SizeBits < 2)
        Name = Signed ? "pli" : "pld";

    if (Rn == 15) {
        uint32_t Imm12 = Hw2 & 0xFFF;
        bool U = Hw1 & 0x80;
        snprintf(Operand, sizeof(Operand), "[pc, #%s%u]", U ? "" : "-", Imm12);
        Out->Target    = U ? ((Pc + 4) & ~3u) + Imm12 : ((Pc + 4) & ~3u) - Imm12;
        Out->HasTarget = true;
    } else if (Hw1 & 0x80) {
        snprintf(Operand, sizeof(Operand), "[%s, #%u]", R[Rn], Hw2 & 0xFFF);
    } else if (Hw2 & 0x800) {
        uint32_t Imm8 = Hw2 & 0xFF;
        bool P = Hw2 & 0x400;
        const char* Sign = (Hw2 & 0x200) ? "" : "-";
        bool W = Hw2 & 0x100;

        if (P) {
            snprintf(Operand, sizeof(Operand), "[%s, #%s%u]%s", R[Rn], Sign, Imm8, W ? "!" : "");
        } else {
            snprintf(Operand, sizeof(Operand), "[%s], #%s%u", R[Rn], Sign, Imm8);
        }
    } else if (!(Hw2 & 0xFC0)) {
        uint32_t Amount = (Hw2 >> 4) & 3;

        if (Amount) {
            snprintf(Operand, sizeof(Operand), "[%s, %s, lsl #%u]", R[Rn], R[Hw2 & 15], Amount);
        } else {
            snprintf(Operand, sizeof(Operand), "[%s, %s]", R[Rn], R[Hw2 & 15]);
        }
    } else {
        CortexmDisasmUnknown32(Out, Hw1, Hw2);
        return;
    }

    if (Load && Rt == 15 && SizeBits < 2) {
        CortexmDisasmf(Out, "%s %s", Name, Operand);
    } else {
        CortexmDisasmf(Out, "%s.w %s, %s", Name, R[Rt], Operand);
    }
}

static void
CortexmDisasmDataRegister(cortexm_disasm* Out, uint32_t Hw1, uint32_t Hw2)
{
    const char** R = CortexmRegisterNames;
    uint32_t Op1 = (Hw1 >> 4) & 15;
    uint32_t Op2 = (Hw2 >> 4) & 15;
    uint32_t Rn = Hw1 & 15;
    uint32_t Rd = (Hw2 >> 8) & 15;
    uint32_t Rm = Hw2 & 15;

    if ((Hw2 & 0xF000) != 0xF000) {
        CortexmDisasmUnknown32(Out, Hw1, Hw2);
        return;
    }

    if (Op1 < 8 && !Op2) {
        CortexmDisasmf(Out, "%s%s.w %s, %s, %s", CortexmShiftNames[Op1 >> 1], (Op1 & 1) ? "s" : "", R[Rd], R[Rn], R[Rm]);
        return;
    }

    if (Op1 < 6 && (Op2 & 8)) {
        const char* Names[6]{"sxth", "uxth", "sxtb16", "uxtb16", "sxtb", "uxtb"};
        const char* AddNames[6]{"sxtah", "uxtah", "sxtab16", "uxtab16", "sxtab", "uxtab"};
        char Rotate[16]{};

        if (Op2 & 3)
            snprintf(Rotate, sizeof(Rotate), ", ror #%u", (Op2 & 3) * 8);

        if (Rn == 15) {
            CortexmDisasmf(Out, "%s.w %s, %s%s", Names[Op1], R[Rd], R[Rm], Rotate);
        } else {
            CortexmDisasmf(Out, "%s %s, %s, %s%s", AddNames[Op1], R[Rd], R[Rn], R[Rm], Rotate);
        }

        return;
    }

    if ((Op1 & 12) == 8 && (Op2 & 12) == 8) {
        uint32_t Op = (Op1 & 3) << 2 | (Op2 & 3);
        const char* Names[16]{"qadd", "qdadd", "qsub", "qdsub", "rev.w", "rev16.w", "rbit", "revsh.w",
                              "",     "",      "",     "",      "clz",   "",        "",     ""};

        if (!*Names[Op]) {
            CortexmDisasmUnknown32(Out, Hw1, Hw2);
        } else if (Op < 4) {
            CortexmDisasmf(Out, "%s %s, %s, %s", Names[Op], R[Rd], R[Rm], R[Rn]);
        } else {
            CortexmDisasmf(Out, "%s %s, %s", Names[Op], R[Rd], R[Rm]);
        }

        return;
    }

    CortexmDisasmUnknown32(Out, Hw1, Hw2);
}

static void
CortexmDisasmMultiply(cortexm_disasm* Out, uint32_t Hw1, uint32_t Hw2)
{
    const char** R = CortexmRegisterNames;
    uint32_t Op1 = (Hw1 >> 4) & 7;
    uint32_t Op2 = (Hw2 >> 4) & 3;
    uint32_t Ra = Hw2 >> 12;
    uint32_t Rd = (Hw2 >> 8) & 15;
    uint32_t Rn = Hw1 & 15;
    uint32_t Rm = Hw2 & 15;
    char Name[16];

    if (Op1 == 0 && Op2 < 2) {
        snprintf(Name, sizeof(Name), "%s", Op2 ? "mls" : (Ra == 15 ? "mul" : "mla"));
    } else if (Op1 == 1) {
        snprintf(Name, sizeof(Name), "%s%c%c", Ra == 15 ? "smul" : "smla", (Op2 & 2) ? 't' : 'b', (Op2 & 1) ? 't' : 'b');
    } else if (Op1 == 3 && !(Op2 & 2)) {
        snprintf(Name, sizeof(Name), "%s%c", Ra == 15 ? "smulw" : "smlaw", (Op2 & 1) ? 't' : 'b');
    } else if (Op1 == 5 && !(Op2 & 2)) {
        snprintf(Name, sizeof(Name), "%s%s", Ra == 15 ? "smmul" : "smmla", (Op2 & 1) ? "r" : "");
    } else if (Op1 == 6 && !(Op2 & 2)) {
        snprintf(Name, sizeof(Name), "smmls%s", (Op2 & 1) ? "r" : "");
    } else {
        CortexmDisasmUnknown32(Out, Hw1, Hw2);
        return;
    }

    if (Ra == 15 && Op1 != 6 && !(Op1 == 0 && Op2)) {
        CortexmDisasmf(Out, "%s %s, %s, %s", Name, R[Rd], R[Rn], R[Rm]);
    } else {
        CortexmDisasmf(Out, "%s %s, %s, %s, %s", Name, R[Rd], R[Rn], R[Rm], R[Ra]);
    }
}

static void
CortexmDisasmLongMultiply(cortexm_disasm* Out, uint32_t Hw1, uint32_t Hw2)
{
    const char** R = CortexmRegisterNames;
    uint32_t Op1 = (Hw1 >> 4) & 7;
    uint32_t Op2 = (Hw2 >> 4) & 15;
    uint32_t Lo = Hw2 >> 12;
    uint32_t Hi = (Hw2 >> 8) & 15;
    uint32_t Rn = Hw1 & 15;
    uint32_t Rm = Hw2 & 15;

    switch (Op1 << 4 | Op2) {
        case 0x1F:
        case 0x3F: {
            CortexmDisasmf(Out, "%s %s, %s, %s", Op1 == 1 ? "sdiv" : "udiv", R[Hi], R[Rn], R[Rm]);
        } break;

        case 0x00:
        case 0x20:
        case 0x40:
        case 0x60:
        case 0x66: {
            const char* Name = Op2 == 6 ? "umaal" : (Op1 == 0 ? "smull" : Op1 == 2 ? "umull" : Op1 == 4 ? "smlal" : "umlal");
            CortexmDisasmf(Out, "%s %s, %s, %s, %s", Name, R[Lo], R[Hi], R[Rn], R[Rm]);
        } break;

        default: {
            CortexmDisasmUnknown32(Out, Hw1, Hw2);
        } break;
    }
}

static void
CortexmDisasm32(cortexm_disasm* Out, uint32_t Pc, uint32_t Hw1, uint32_t Hw2)
{
    uint32_t Op1 = (Hw1 >> 11) & 3;
    uint32_t Op2 = (Hw1 >> 4) & 0x7F;

    if (Op1 == 1 && !(Op2 & 0x64)) {
        CortexmDisasmMultiple32(Out, Hw1, Hw2);
    } else if (Op1 == 1 && (Op2 & 0x64) == 0x04) {
        CortexmDisasmDual(Out, Hw1, Hw2);
    } else if (Op1 == 1 && (Op2 & 0x60) == 0x20) {
        CortexmDisasmShiftedRegister(Out, Hw1, Hw2);
    } else if (Op1 == 2 && (Hw2 & 0x8000)) {
        CortexmDisasmBranchMisc(Out, Pc, Hw1, Hw2);
    } else if (Op1 == 2 && !(Op2 & 0x20)) {
        CortexmDisasmModifiedImmediate(Out, Hw1, Hw2);
    } else if (Op1 == 2) {
        CortexmDisasmPlainImmediate(Out, Pc, Hw1, Hw2);
    } else if (Op1 == 3 && !(Op2 & 0x60)) {
        CortexmDisasmLoadStore32(Out, Pc, Hw1, Hw2);
    } else if (Op1 == 3 && (Op2 & 0x70) == 0x20) {
        CortexmDisasmDataRegister(Out, Hw1, Hw2);
    } else if (Op1 == 3 && (Op2 & 0x78) == 0x30) {
        CortexmDisasmMultiply(Out, Hw1, Hw2);
    } else if (Op1 == 3 && (Op2 & 0x78) == 0x38) {
        CortexmDisasmLongMultiply(Out, Hw1, Hw2);
    } else {
        CortexmDisasmUnknown32(Out, Hw1, Hw2);
    }
}

static void
CortexmDisasmTidy(cortexm_disasm* Out, uint32_t It, bool Wide)
{
    char* Zero = strstr(Out->Text, ", #0]");
    if (Zero)
        memmove(Zero, Zero + 4, strlen(Zero + 4) + 1);

    if (!(It & 15) || !strncmp(Out->Text, "it", 2))
        return;

    uint32_t Length = (uint32_t)strcspn(Out->Text, " .");
    uint32_t Keep = Length;

    if (!Wide && Length >= 4 && Out->Text[Length - 1] == 's')
        --Keep;

    char Text[sizeof(Out->Text)];
    snprintf(Text, sizeof(Text), "%.*s%s%s", (int)Keep, Out->Text, CortexmConditionNames[It >> 4], Out->Text + Length);
    memcpy(Out->Text, Text, sizeof(Text));
}

static uint32_t
CortexmDisasm(cortexm_disasm* Out, uint32_t Pc, uint32_t Hw1, uint32_t Hw2, uint32_t It)
{
    Out->Text[0]   = 0;
    Out->Target    = 0;
    Out->HasTarget = false;

    bool Wide = (Hw1 >> 11) >= 0x1D;

    if (Wide) {
        CortexmDisasm32(Out, Pc, Hw1, Hw2);
    } else {
        CortexmDisasm16(Out, Pc, Hw1);
    }

    CortexmDisasmTidy(Out, It, Wide);
    return Wide ? 4 : 2;
}
