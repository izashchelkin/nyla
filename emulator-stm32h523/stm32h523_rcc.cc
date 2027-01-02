#define STM32_HSI_HZ 64000000u
#define STM32_CSI_HZ 4000000u
#define STM32_HSE_HZ 8000000u
#define STM32_LSI_HZ 32000u

#define RCC_CR       0x00
#define RCC_HSICFGR  0x10
#define RCC_CFGR1    0x1C
#define RCC_CFGR2    0x20
#define RCC_PLL1CFGR 0x28
#define RCC_PLL1DIVR 0x34
#define RCC_PLL2DIVR 0x3C
#define RCC_PLL3DIVR 0x44
#define RCC_AHB1RSTR 0x60
#define RCC_AHB2RSTR 0x64
#define RCC_APB1RSTR 0x74
#define RCC_AHB1ENR  0x88
#define RCC_AHB2ENR  0x8C
#define RCC_APB1ENR  0x9C
#define RCC_BDCR     0xF0
#define RCC_RSR      0xF4
#define RCC_SIZE     0x118

#define PWR_VOSCR 0x10
#define PWR_VOSSR 0x14
#define PWR_SIZE  0x108

#define FLASH_ACR  0x00
#define FLASH_SIZE 0x400

struct stm32_rcc
{
    uint32_t Rcc[RCC_SIZE / 4];
    uint32_t Pwr[PWR_SIZE / 4];
    uint32_t Flash[FLASH_SIZE / 4];
    uint32_t Hclk;
    uint32_t ApbDivider;
    uint32_t TimerDivider;
};

static void
Stm32Merge(uint32_t* Register, uint32_t Value, uint32_t Mask)
{
    *Register = (*Register & ~Mask) | (Value & Mask);
}

static uint32_t
RccHsi(stm32_rcc* Rcc)
{
    return STM32_HSI_HZ >> ((Rcc->Rcc[RCC_CR / 4] >> 3) & 3);
}

static uint32_t
RccPll1(stm32_rcc* Rcc)
{
    uint32_t Config = Rcc->Rcc[RCC_PLL1CFGR / 4];
    uint32_t Divider = Rcc->Rcc[RCC_PLL1DIVR / 4];
    uint32_t M = (Config >> 8) & 63;
    uint32_t N = (Divider & 0x1FF) + 1;
    uint32_t P = ((Divider >> 9) & 0x7F) + 1;
    uint32_t Source = 0;

    switch (Config & 3) {
        case 1: {
            Source = RccHsi(Rcc);
        } break;

        case 2: {
            Source = STM32_CSI_HZ;
        } break;

        case 3: {
            Source = STM32_HSE_HZ;
        } break;
    }

    if (!M || !(Rcc->Rcc[RCC_CR / 4] & (1u << 25)))
        return 0;

    return (uint32_t)((uint64_t)Source / M * N / P);
}

static void
RccClocks(stm32_rcc* Rcc)
{
    uint32_t Sysclk = 0;

    switch (Rcc->Rcc[RCC_CFGR1 / 4] & 3) {
        case 0: {
            Sysclk = RccHsi(Rcc);
        } break;

        case 1: {
            Sysclk = STM32_CSI_HZ;
        } break;

        case 2: {
            Sysclk = STM32_HSE_HZ;
        } break;

        case 3: {
            Sysclk = RccPll1(Rcc);
        } break;
    }

    uint32_t Hpre = Rcc->Rcc[RCC_CFGR2 / 4] & 15;
    uint32_t Ppre = (Rcc->Rcc[RCC_CFGR2 / 4] >> 4) & 7;
    uint32_t AhbDividers[8]{2, 4, 8, 16, 64, 128, 256, 512};

    Rcc->Hclk         = Hpre < 8 ? Sysclk : Sysclk / AhbDividers[Hpre - 8];
    Rcc->ApbDivider   = Ppre < 4 ? 1 : 1u << (Ppre - 3);
    Rcc->TimerDivider = Ppre < 4 ? 1 : 1u << (Ppre - 4);
}

static void
RccCheckFlash(cortexm* Cpu, stm32_rcc* Rcc)
{
    uint32_t Rates[4]{20000000, 30000000, 34000000, 42000000};
    uint32_t Limits[4]{100000000, 150000000, 200000000, 250000000};
    uint32_t Vos = (Rcc->Pwr[PWR_VOSSR / 4] >> 14) & 3;
    uint32_t Latency = Rcc->Flash[FLASH_ACR / 4] & 15;

    if (Rcc->Hclk > Limits[Vos]) {
        CortexmHalt(Cpu, "rcc: hclk %u Hz exceeds VOS%u limit", Rcc->Hclk, 3 - Vos);
    } else if (Rcc->Hclk > (Latency + 1) * Rates[Vos]) {
        CortexmHalt(Cpu, "flash: %u wait states too few for %u Hz at VOS%u", Latency, Rcc->Hclk, 3 - Vos);
    }
}

static void
RccReset(stm32_rcc* Rcc)
{
    memset(Rcc, 0, sizeof(*Rcc));

    Rcc->Rcc[RCC_CR / 4]       = 0x2B;
    Rcc->Rcc[RCC_HSICFGR / 4]  = 0x00400000;
    Rcc->Rcc[RCC_PLL1DIVR / 4] = 0x01010280;
    Rcc->Rcc[RCC_PLL2DIVR / 4] = 0x01010280;
    Rcc->Rcc[RCC_PLL3DIVR / 4] = 0x01010280;
    Rcc->Rcc[RCC_AHB1ENR / 4]  = 0xD0000100;
    Rcc->Rcc[RCC_AHB2ENR / 4]  = 0xC0000000;
    Rcc->Rcc[RCC_RSR / 4]      = 0x0C000000;
    Rcc->Pwr[PWR_VOSSR / 4]    = 0x2008;
    Rcc->Flash[FLASH_ACR / 4]  = 0x13;
    RccClocks(Rcc);
}

static void
RccWrite(cortexm* Cpu, stm32_rcc* Rcc, uint32_t Offset, uint32_t Value, uint32_t Mask)
{
    uint32_t* Register = Rcc->Rcc + Offset / 4;

    switch (Offset) {
        case RCC_CR: {
            Stm32Merge(Register, Value, Mask & 0x151D151D);

            uint32_t On = *Register & 0x15011101;
            *Register = (*Register & ~0x2A022222u) | On << 1 | 0x20;
        } break;

        case RCC_CFGR1: {
            Stm32Merge(Register, Value, Mask & ~0x18u);

            uint32_t Switch = *Register & 3;
            uint32_t Ready[4]{1u << 1, 1u << 9, 1u << 17, 1u << 25};
            if (!(Rcc->Rcc[RCC_CR / 4] & Ready[Switch])) {
                CortexmHalt(Cpu, "rcc: sysclk switched to clock %u that is not ready", Switch);
                return;
            }

            *Register = (*Register & ~0x18u) | Switch << 3;
        } break;

        case 0x54: {
        } break;

        case 0x58: {
        } break;

        case RCC_BDCR: {
            Stm32Merge(Register, Value, Mask & ~0x08000002u);
            *Register = (*Register & ~0x08000002u) | (*Register & 1) << 1 | (*Register & (1u << 26)) << 1;
        } break;

        case RCC_RSR: {
            if (Value & Mask & (1u << 23))
                *Register = 0;
        } break;

        default: {
            Stm32Merge(Register, Value, Mask);
        } break;
    }

    RccClocks(Rcc);
}

static void
PwrWrite(stm32_rcc* Rcc, uint32_t Offset, uint32_t Value, uint32_t Mask)
{
    if (Offset == PWR_VOSSR)
        return;

    Stm32Merge(Rcc->Pwr + Offset / 4, Value, Mask);

    if (Offset == PWR_VOSCR)
        Rcc->Pwr[PWR_VOSSR / 4] = 0x2008 | ((Rcc->Pwr[PWR_VOSCR / 4] >> 4) & 3) << 14;
}
