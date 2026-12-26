#define IWDG_EWIF (1u << 14)

struct stm32_iwdg
{
    uint32_t Pr;
    uint32_t Rlr;
    uint32_t Winr;
    uint32_t Ewcr;
    uint32_t Sr;
    uint32_t Counter;
    uint64_t Cycles;
    bool     Running;
    bool     Unlocked;
};

static void
IwdgReset(stm32_iwdg* Iwdg)
{
    memset(Iwdg, 0, sizeof(*Iwdg));

    Iwdg->Rlr     = 0xFFF;
    Iwdg->Winr    = 0xFFF;
    Iwdg->Counter = 0xFFF;
}

static void
IwdgTick(cortexm* Cpu, stm32_iwdg* Iwdg, uint32_t Hclk)
{
    if (!Iwdg->Running)
        return;

    uint64_t Period = (uint64_t)MAX(Hclk / STM32_LSI_HZ, 1u) * (4u << Iwdg->Pr);
    if (++Iwdg->Cycles < Period)
        return;

    Iwdg->Cycles = 0;
    --Iwdg->Counter;

    if ((Iwdg->Ewcr & (1u << 15)) && Iwdg->Counter == (Iwdg->Ewcr & 0xFFF))
        Iwdg->Sr |= IWDG_EWIF;

    if (!Iwdg->Counter)
        CortexmHalt(Cpu, "iwdg: watchdog reset");
}

static bool
IwdgLine(stm32_iwdg* Iwdg)
{
    return (Iwdg->Sr & IWDG_EWIF) && (Iwdg->Ewcr & (1u << 15));
}

static uint32_t
IwdgRead(cortexm* Cpu, stm32_iwdg* Iwdg, uint32_t Offset)
{
    switch (Offset) {
        case 0x00: {
            return 0;
        } break;

        case 0x04: {
            return Iwdg->Pr;
        } break;

        case 0x08: {
            return Iwdg->Rlr;
        } break;

        case 0x0C: {
            return Iwdg->Sr | (uint32_t)Iwdg->Running << 8;
        } break;

        case 0x10: {
            return Iwdg->Winr;
        } break;

        case 0x14: {
            return Iwdg->Ewcr & ~(1u << 14);
        } break;
    }

    CortexmHalt(Cpu, "iwdg: read of unknown register %03x", Offset);
    return 0;
}

static void
IwdgWrite(cortexm* Cpu, stm32_iwdg* Iwdg, uint32_t Offset, uint32_t Value, uint32_t Mask)
{
    if (Offset == 0x00) {
        uint32_t Key = Value & Mask & 0xFFFF;
        Iwdg->Unlocked = Key == 0x5555;

        if (Key == 0xCCCC)
            Iwdg->Running = true;

        if (Key != 0xAAAA)
            return;

        if (Iwdg->Winr < 0xFFF && Iwdg->Counter > Iwdg->Winr) {
            CortexmHalt(Cpu, "iwdg: reload outside the window (counter %u, window %u)", Iwdg->Counter, Iwdg->Winr);
            return;
        }

        Iwdg->Counter = Iwdg->Rlr;
        Iwdg->Cycles  = 0;
        return;
    }

    if (!Iwdg->Unlocked) {
        CortexmHalt(Cpu, "iwdg: write of locked register %03x = %08x", Offset, Value);
        return;
    }

    switch (Offset) {
        case 0x04: {
            Stm32Merge(&Iwdg->Pr, Value, Mask & 15);
            Iwdg->Pr = MIN(Iwdg->Pr, 8u);
        } break;

        case 0x08: {
            Stm32Merge(&Iwdg->Rlr, Value, Mask & 0xFFF);
        } break;

        case 0x10: {
            Stm32Merge(&Iwdg->Winr, Value, Mask & 0xFFF);
        } break;

        case 0x14: {
            if (Value & Mask & (1u << 14))
                Iwdg->Sr &= ~IWDG_EWIF;

            Stm32Merge(&Iwdg->Ewcr, Value, Mask & 0x8FFF);
        } break;

        default: {
            CortexmHalt(Cpu, "iwdg: write of unknown register %03x = %08x", Offset, Value);
        } break;
    }
}
