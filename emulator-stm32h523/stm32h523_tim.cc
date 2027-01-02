#define TIM_CR1_CEN      (1u << 0)
#define TIM_CR1_UDIS     (1u << 1)
#define TIM_CR1_URS      (1u << 2)
#define TIM_CR1_OPM      (1u << 3)
#define TIM_CR1_ARPE     (1u << 7)
#define TIM_CR1_UIFREMAP (1u << 11)

#define TIM_DIER_UIE (1u << 0)
#define TIM_DIER_UDE (1u << 8)

struct stm32_tim
{
    uint32_t Cr1;
    uint32_t Cr2;
    uint32_t Dier;
    uint32_t Sr;
    uint32_t Cnt;
    uint32_t Psc;
    uint32_t Arr;
    uint32_t PscShadow;
    uint32_t ArrShadow;
    uint32_t PscCount;
    bool     Request;
};

static void
TimReset(stm32_tim* Tim)
{
    memset(Tim, 0, sizeof(*Tim));

    Tim->Arr       = 0xFFFF;
    Tim->ArrShadow = 0xFFFF;
}

static void
TimUpdate(stm32_tim* Tim, bool Flag)
{
    Tim->PscShadow = Tim->Psc;
    Tim->ArrShadow = Tim->Arr;

    if (!Flag)
        return;

    Tim->Sr      |= 1;
    Tim->Request |= (Tim->Dier & TIM_DIER_UDE) != 0;
}

static void
TimTick(stm32_tim* Tim)
{
    if (!(Tim->Cr1 & TIM_CR1_CEN))
        return;

    if (Tim->PscCount++ < Tim->PscShadow)
        return;

    Tim->PscCount = 0;

    uint32_t Arr = (Tim->Cr1 & TIM_CR1_ARPE) ? Tim->ArrShadow : Tim->Arr;
    if (!Arr)
        return;

    if (Tim->Cnt < Arr) {
        ++Tim->Cnt;
        return;
    }

    Tim->Cnt = 0;
    if (Tim->Cr1 & TIM_CR1_UDIS)
        return;

    TimUpdate(Tim, true);

    if (Tim->Cr1 & TIM_CR1_OPM)
        Tim->Cr1 &= ~TIM_CR1_CEN;
}

static bool
TimLine(stm32_tim* Tim)
{
    return Tim->Sr & Tim->Dier & TIM_DIER_UIE;
}

static uint64_t
TimUntilUpdate(stm32_tim* Tim)
{
    uint32_t Arr = (Tim->Cr1 & TIM_CR1_ARPE) ? Tim->ArrShadow : Tim->Arr;
    uint64_t Counts = Arr > Tim->Cnt ? Arr - Tim->Cnt + 1 : 1;
    return Counts * (Tim->PscShadow + 1) - Tim->PscCount;
}

static void
TimSkip(stm32_tim* Tim, uint64_t Ticks)
{
    Ticks += Tim->PscCount;
    uint32_t Period = Tim->PscShadow + 1;
    Tim->Cnt     += (uint32_t)(Ticks / Period);
    Tim->PscCount = (uint32_t)(Ticks % Period);
}

static uint32_t
TimRead(cortexm* Cpu, stm32_tim* Tim, uint32_t Offset)
{
    switch (Offset) {
        case 0x00: {
            return Tim->Cr1;
        } break;

        case 0x04: {
            return Tim->Cr2;
        } break;

        case 0x0C: {
            return Tim->Dier;
        } break;

        case 0x10: {
            return Tim->Sr;
        } break;

        case 0x14: {
            return 0;
        } break;

        case 0x24: {
            uint32_t Remap = (Tim->Cr1 & TIM_CR1_UIFREMAP) ? (Tim->Sr & 1) << 31 : 0;
            return Tim->Cnt | Remap;
        } break;

        case 0x28: {
            return Tim->Psc;
        } break;

        case 0x2C: {
            return Tim->Arr;
        } break;
    }

    CortexmHalt(Cpu, "tim: read of unknown register %03x", Offset);
    return 0;
}

static void
TimWrite(cortexm* Cpu, stm32_tim* Tim, uint32_t Offset, uint32_t Value, uint32_t Mask)
{
    switch (Offset) {
        case 0x00: {
            Stm32Merge(&Tim->Cr1, Value, Mask & 0x1F8F);
        } break;

        case 0x04: {
            Stm32Merge(&Tim->Cr2, Value, Mask & 0x70);
        } break;

        case 0x0C: {
            Stm32Merge(&Tim->Dier, Value, Mask & (TIM_DIER_UIE | TIM_DIER_UDE));
        } break;

        case 0x10: {
            Tim->Sr &= Value | ~Mask;
        } break;

        case 0x14: {
            if (!(Value & Mask & 1))
                break;

            Tim->Cnt      = 0;
            Tim->PscCount = 0;
            TimUpdate(Tim, !(Tim->Cr1 & TIM_CR1_URS));
        } break;

        case 0x24: {
            Stm32Merge(&Tim->Cnt, Value, Mask & 0xFFFF);
        } break;

        case 0x28: {
            Stm32Merge(&Tim->Psc, Value, Mask & 0xFFFF);
        } break;

        case 0x2C: {
            Stm32Merge(&Tim->Arr, Value, Mask & 0xFFFF);
        } break;

        default: {
            CortexmHalt(Cpu, "tim: write of unknown register %03x = %08x", Offset, Value);
        } break;
    }
}
