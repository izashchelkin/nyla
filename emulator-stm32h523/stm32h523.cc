#define STM32_FLASH_BASE 0x08000000u
#define STM32_FLASH_SIZE (256u << 10)
#define STM32_SRAM_BASE  0x20000000u
#define STM32_SRAM_SIZE  (272u << 10)

#define STM32_CODE_END 0x20000000u
#define STM32_APB_BASE 0x40000000u
#define STM32_APB_END  0x40020000u

#define STM32_IRQ_GPDMA1 27
#define STM32_IRQ_IWDG   35
#define STM32_IRQ_TIM6   49
#define STM32_IRQ_TIM7   50
#define STM32_IRQ_GPDMA2 90
#define STM32_IRQ_ICACHE 104

#define STM32_REQ_TIM6 4
#define STM32_REQ_TIM7 5

#define STM32_NONE   0
#define STM32_RCC    1
#define STM32_PWR    2
#define STM32_FLASHR 3
#define STM32_IWDG   4
#define STM32_TIM6   5
#define STM32_TIM7   6
#define STM32_GPDMA1 7
#define STM32_GPDMA2 8
#define STM32_CRC    9
#define STM32_ICACHE 10
#define STM32_RNG    11
#define STM32_GPIOA  12

#define STM32_HSI48_READY (1u << 13)

struct stm32h523
{
    cortexm      Cpu;
    stm32_rcc    Rcc;
    stm32_icache Icache;
    stm32_gpio   Gpio[STM32_GPIO_COUNT];
    stm32_tim    Tim6;
    stm32_tim    Tim7;
    stm32_gpdma  Gpdma[2];
    stm32_crc    Crc;
    stm32_rng    Rng;
    stm32_iwdg   Iwdg;
    uint32_t     TimerPhase;
    uint32_t     FlashLine;
    uint32_t     PrefetchLine;
    uint64_t     FlashBusy;
    uint64_t     PrefetchDone;
    uint64_t     PortFree[2];
    uint64_t     ApbFree;
    uint64_t     ApbBuffer;
    uint32_t     DmaBus;
    uint8_t      Flash[STM32_FLASH_SIZE];
    uint8_t      Sram[STM32_SRAM_SIZE];

    byteview Elf;
    FILE*    GpioFiles[STM32_GPIO_COUNT];
};

static stm32h523 Stm32{};

static void
Stm32Reset()
{
    memset(&Stm32, 0, offsetof(stm32h523, Elf));

    RccReset(&Stm32.Rcc);
    Stm32.Icache.Cr = ICACHE_WAYSEL;
    IcacheInvalidate(&Stm32.Icache);
    TimReset(&Stm32.Tim6);
    TimReset(&Stm32.Tim7);
    GpdmaReset(Stm32.Gpdma + 0);
    GpdmaReset(Stm32.Gpdma + 1);
    CrcReset(&Stm32.Crc);
    RngReset(&Stm32.Rng);
    IwdgReset(&Stm32.Iwdg);

    for (uint32_t port = 0; port < STM32_GPIO_COUNT; ++port)
        GpioReset(Stm32.Gpio + port, port);
}

static uint8_t*
Stm32Memory(uint32_t Address, uint32_t Size)
{
    uint64_t End = (uint64_t)Address + Size;

    if (Address >= STM32_FLASH_BASE && End <= (uint64_t)STM32_FLASH_BASE + STM32_FLASH_SIZE)
        return Stm32.Flash + (Address - STM32_FLASH_BASE);

    if (Address >= STM32_SRAM_BASE && End <= (uint64_t)STM32_SRAM_BASE + STM32_SRAM_SIZE)
        return Stm32.Sram + (Address - STM32_SRAM_BASE);

    return nullptr;
}

static bool
Stm32Clocked(uint32_t Block)
{
    uint32_t* Rcc = Stm32.Rcc.Rcc;

    if (Block >= STM32_GPIOA)
        return Rcc[RCC_AHB2ENR / 4] & (1u << (Block - STM32_GPIOA));

    switch (Block) {
        case STM32_TIM6: {
            return Rcc[RCC_APB1ENR / 4] & (1u << 4);
        } break;

        case STM32_TIM7: {
            return Rcc[RCC_APB1ENR / 4] & (1u << 5);
        } break;

        case STM32_GPDMA1: {
            return Rcc[RCC_AHB1ENR / 4] & (1u << 0);
        } break;

        case STM32_GPDMA2: {
            return Rcc[RCC_AHB1ENR / 4] & (1u << 1);
        } break;

        case STM32_CRC: {
            return Rcc[RCC_AHB1ENR / 4] & (1u << 12);
        } break;

        case STM32_RNG: {
            return Rcc[RCC_AHB2ENR / 4] & (1u << 18);
        } break;
    }

    return true;
}

static uint32_t
Stm32Block(cortexm* Cpu, uint32_t Address, uint32_t* Offset)
{
    uint32_t Bases[STM32_GPIOA]{0,          0x44020C00, 0x44020800, 0x40022000, 0x40003000, 0x40001000,
                                0x40001400, 0x40020000, 0x40021000, 0x40023000, 0x40030400, 0x420C0800};
    uint32_t Sizes[STM32_GPIOA]{0, RCC_SIZE, PWR_SIZE, FLASH_SIZE, 0x18, 0x30, 0x30, 0x450, 0x450, 0x18, 0x18, 0x0C};
    const char* Names[STM32_GPIOA]{"", "rcc", "pwr", "flash", "iwdg", "tim6", "tim7", "gpdma1", "gpdma2", "crc", "icache", "rng"};

    Address &= ~0x10000000u;
    uint32_t Block = STM32_NONE;

    for (uint32_t i = 1; i < STM32_GPIOA; ++i) {
        if (Address - Bases[i] < Sizes[i]) {
            Block = i;
            *Offset = Address - Bases[i];
        }
    }

    uint32_t Port = (Address - 0x42020000) / 0x400;
    if (Address >= 0x42020000 && Port < STM32_GPIO_COUNT) {
        Block = STM32_GPIOA + Port;
        *Offset = (Address - 0x42020000) % 0x400;
    }

    if (Block && !Stm32Clocked(Block)) {
        if (Block >= STM32_GPIOA) {
            CortexmHalt(Cpu, "gpio%c accessed with its clock disabled", 'a' + (Block - STM32_GPIOA));
        } else {
            CortexmHalt(Cpu, "%s accessed with its clock disabled", Names[Block]);
        }

        return STM32_NONE;
    }

    return Block;
}

static uint32_t
Stm32Read(cortexm* Cpu, uint32_t Block, uint32_t Offset)
{
    if (Block >= STM32_GPIOA)
        return GpioRead(Cpu, Stm32.Gpio + (Block - STM32_GPIOA), Offset);

    switch (Block) {
        case STM32_RCC: {
            return Stm32.Rcc.Rcc[Offset / 4];
        } break;

        case STM32_PWR: {
            return Stm32.Rcc.Pwr[Offset / 4];
        } break;

        case STM32_FLASHR: {
            return Stm32.Rcc.Flash[Offset / 4];
        } break;

        case STM32_ICACHE: {
            return IcacheRead(Cpu, &Stm32.Icache, Offset);
        } break;

        case STM32_IWDG: {
            return IwdgRead(Cpu, &Stm32.Iwdg, Offset);
        } break;

        case STM32_TIM6: {
            return TimRead(Cpu, &Stm32.Tim6, Offset);
        } break;

        case STM32_TIM7: {
            return TimRead(Cpu, &Stm32.Tim7, Offset);
        } break;

        case STM32_GPDMA1:
        case STM32_GPDMA2: {
            return GpdmaRead(Cpu, Stm32.Gpdma + (Block - STM32_GPDMA1), Offset);
        } break;

        case STM32_CRC: {
            return CrcRead(Cpu, &Stm32.Crc, Offset);
        } break;

        case STM32_RNG: {
            bool Hsi48 = Stm32.Rcc.Rcc[RCC_CR / 4] & STM32_HSI48_READY;
            return RngRead(Cpu, &Stm32.Rng, Offset, Hsi48);
        } break;
    }

    return 0;
}

static void
Stm32ResetLines(uint32_t Offset, uint32_t Lines)
{
    for (uint32_t bit = 0; Lines >> bit; ++bit) {
        if (!((Lines >> bit) & 1))
            continue;

        if (Offset == RCC_AHB1RSTR && bit < 2)
            GpdmaReset(Stm32.Gpdma + bit);

        if (Offset == RCC_AHB1RSTR && bit == 12)
            CrcReset(&Stm32.Crc);

        if (Offset == RCC_AHB2RSTR && bit < STM32_GPIO_COUNT)
            GpioReset(Stm32.Gpio + bit, bit);

        if (Offset == RCC_AHB2RSTR && bit == 18)
            RngReset(&Stm32.Rng);

        if (Offset == RCC_APB1RSTR && bit == 4)
            TimReset(&Stm32.Tim6);

        if (Offset == RCC_APB1RSTR && bit == 5)
            TimReset(&Stm32.Tim7);
    }
}

static void
Stm32Write(cortexm* Cpu, uint32_t Block, uint32_t Offset, uint32_t Value, uint32_t Mask)
{
    if (Block >= STM32_GPIOA) {
        GpioWrite(Cpu, Stm32.Gpio + (Block - STM32_GPIOA), Stm32.GpioFiles[Block - STM32_GPIOA], Offset, Value, Mask);
        return;
    }

    switch (Block) {
        case STM32_RCC: {
            RccWrite(Cpu, &Stm32.Rcc, Offset, Value, Mask);

            if (Offset == RCC_AHB1RSTR || Offset == RCC_AHB2RSTR || Offset == RCC_APB1RSTR)
                Stm32ResetLines(Offset, Value & Mask);
        } break;

        case STM32_PWR: {
            PwrWrite(&Stm32.Rcc, Offset, Value, Mask);
        } break;

        case STM32_FLASHR: {
            Stm32Merge(Stm32.Rcc.Flash + Offset / 4, Value, Mask);
        } break;

        case STM32_ICACHE: {
            IcacheWrite(Cpu, &Stm32.Icache, Offset, Value, Mask);
        } break;

        case STM32_IWDG: {
            IwdgWrite(Cpu, &Stm32.Iwdg, Offset, Value, Mask);
        } break;

        case STM32_TIM6: {
            TimWrite(Cpu, &Stm32.Tim6, Offset, Value, Mask);
        } break;

        case STM32_TIM7: {
            TimWrite(Cpu, &Stm32.Tim7, Offset, Value, Mask);
        } break;

        case STM32_GPDMA1:
        case STM32_GPDMA2: {
            GpdmaWrite(Cpu, Stm32.Gpdma + (Block - STM32_GPDMA1), Offset, Value, Mask);
        } break;

        case STM32_CRC: {
            CrcWrite(Cpu, &Stm32.Crc, Offset, Value, Mask);
        } break;

        case STM32_RNG: {
            RngWrite(Cpu, &Stm32.Rng, Offset, Value, Mask);
        } break;
    }

    if (Block == STM32_RCC || Block == STM32_PWR || Block == STM32_FLASHR)
        RccCheckFlash(Cpu, &Stm32.Rcc);
}

static uint32_t
BusRead(cortexm* Cpu, uint32_t Address, uint32_t Size)
{
    uint8_t* Memory = Stm32Memory(Address, Size);
    if (Memory) {
        uint32_t Value = 0;

        for (uint32_t i = 0; i < Size; ++i)
            Value |= (uint32_t)Memory[i] << (i * 8);

        return Value;
    }

    if ((Address >> 20) == 0xE00)
        return CortexmScsRead(Cpu, Address, Size);

    uint32_t Offset = 0;
    uint32_t Block = Stm32Block(Cpu, Address, &Offset);
    if (Block && (Address & 3) + Size <= 4) {
        uint32_t Word = Stm32Read(Cpu, Block, Offset & ~3u);
        uint32_t Shift = (Address & 3) * 8;

        return Size == 4 ? Word : (Word >> Shift) & ((1u << (Size * 8)) - 1);
    }

    CortexmHalt(Cpu, "%u byte read of unmapped %08x", Size, Address);
    return 0;
}

static void
BusWrite(cortexm* Cpu, uint32_t Address, uint32_t Value, uint32_t Size)
{
    if (Address >= STM32_SRAM_BASE) {
        uint8_t* Memory = Stm32Memory(Address, Size);
        if (Memory) {
            for (uint32_t i = 0; i < Size; ++i)
                Memory[i] = (uint8_t)(Value >> (i * 8));

            return;
        }
    }

    if ((Address >> 20) == 0xE00) {
        CortexmScsWrite(Cpu, Address, Value, Size);
        return;
    }

    uint32_t Offset = 0;
    uint32_t Block = Stm32Block(Cpu, Address, &Offset);
    if (Block && (Address & 3) + Size <= 4) {
        uint32_t Shift = (Address & 3) * 8;
        uint32_t Mask = Size == 4 ? 0xFFFFFFFF : ((1u << (Size * 8)) - 1) << Shift;

        Stm32Write(Cpu, Block, Offset & ~3u, Value << Shift, Mask);
        return;
    }

    CortexmHalt(Cpu, "%u byte write of unmapped %08x = %08x", Size, Address, Value);
}

static uint32_t
BusTarget(uint32_t Address)
{
    if (Address - STM32_FLASH_BASE < STM32_FLASH_SIZE)
        return 1;

    if (Address - STM32_SRAM_BASE < STM32_SRAM_SIZE) {
        if (Address < 0x20020000)
            return 2;

        return Address < 0x20034000 ? 4 : 8;
    }

    if ((Address >> 20) == 0xE00)
        return 0;

    return (Address & ~0x10000000u) < 0x40020000 ? 16 : 32;
}

static bool
BusApb(uint32_t Address)
{
    return (Address & ~0x10000000u) - STM32_APB_BASE < STM32_APB_END - STM32_APB_BASE;
}

static uint64_t
BusAlign(uint64_t Cycle, uint32_t Divider)
{
    return (Cycle + Divider - 1) / Divider * Divider;
}

static uint64_t
BusFlash(uint32_t Line, uint64_t Cycle, bool Code)
{
    uint32_t Acr = Stm32.Rcc.Flash[FLASH_ACR / 4];
    uint32_t Latency = Acr & 15;
    bool Prefetch = (Acr >> 8) & 1;

    if (Line == Stm32.FlashLine)
        return Cycle + 1;

    Stm32.FlashLine = Line;

    if (Code && Line == Stm32.PrefetchLine) {
        uint64_t Start = MAX(Cycle, Stm32.PrefetchDone);
        Stm32.PrefetchLine = Prefetch ? Line + 1 : 0;
        Stm32.PrefetchDone = Start + Latency + 1;
        return Start + 1;
    }

    uint64_t Start = MAX(Cycle, Stm32.FlashBusy);
    if (Code)
        Start = MAX(Start, Stm32.PrefetchDone);

    uint64_t Done = Start + Latency + 1;
    Stm32.FlashBusy = Done;

    if (!Code && Stm32.PrefetchDone > Cycle) {
        Stm32.PrefetchLine = 0;
        Stm32.PrefetchDone = 0;
    }

    if (Prefetch && Code) {
        Stm32.PrefetchLine = Line + 1;
        Stm32.PrefetchDone = Done + Latency;
    }

    return Done;
}

static uint64_t
BusCode(uint32_t Address, uint64_t Cycle, bool Code)
{
    uint32_t Line = Address >> 4;
    bool Cached = (Stm32.Icache.Cr & ICACHE_EN) && !Stm32.Icache.Busy;
    if (!Cached)
        return BusFlash(Line, Cycle, Code);

    if (IcacheAccess(&Stm32.Icache, Line))
        return Cycle + 1;

    return BusFlash(Line, Cycle, Code) + 1;
}

static uint64_t
BusFetch(uint32_t Address, uint64_t Cycle)
{
    uint32_t Port = Address >= STM32_CODE_END;
    if (Stm32.PortFree[Port] > Cycle)
        return 0;

    uint64_t Done = Cycle + 1;
    if (Address - STM32_FLASH_BASE < STM32_FLASH_SIZE)
        Done = BusCode(Address, Cycle, true);

    Stm32.PortFree[Port] = Done;
    return Done + 1;
}

static uint64_t
BusAccess(cortexm* Cpu, uint32_t Address, bool Write)
{
    uint64_t Slot = Cpu->At;

    if ((Address >> 20) == 0xE00) {
        Slot = MAX(Slot, Cpu->Drain);
        Cpu->Accessed = true;
        Cpu->BusCycle = Slot;
        Cpu->At       = Slot + 1;
        return Slot + 2;
    }

    uint32_t Port = Address >= STM32_CODE_END;
    Slot = MAX(Slot, Stm32.PortFree[Port]);
    Slot += (Stm32.DmaBus & BusTarget(Address)) != 0;

    uint64_t Free = Slot + 1;
    uint64_t Ready = Slot + 3;

    if (Address - STM32_FLASH_BASE < STM32_FLASH_SIZE) {
        Free = Write ? Slot + 1 : BusCode(Address, Slot, false);
        Ready = Free + 1;
    } else if (Address - STM32_SRAM_BASE < STM32_SRAM_SIZE) {
        Ready = Slot + 2;
    } else if (BusApb(Address)) {
        uint32_t Divider = Stm32.Rcc.ApbDivider;
        if (Write)
            Slot = MAX(Slot, Stm32.ApbBuffer);

        uint64_t Start = BusAlign(MAX(Slot, Stm32.ApbFree), Divider);
        Stm32.ApbFree = Start + 2 * Divider;

        if (Write) {
            Stm32.ApbBuffer = Start;
            Free            = Slot + 1;
            Ready           = Slot + 2;
        } else {
            Free  = Start + MAX(3u, 2 * Divider);
            Ready = Start + 2 * Divider + 3;
        }
    }

    Stm32.PortFree[Port] = Free;
    Cpu->Accessed = true;
    Cpu->BusCycle = Slot;
    Cpu->At       = Slot + 1;
    Cpu->Drain    = MAX(Cpu->Drain, Ready + 1);

    if (!Write)
        Cpu->Hold = MAX(Cpu->Hold, Ready - 1);

    return Ready;
}

static uint32_t
BusDmaCycles(uint32_t Address)
{
    if (Address - STM32_FLASH_BASE < STM32_FLASH_SIZE)
        return 2 + (Stm32.Rcc.Flash[FLASH_ACR / 4] & 15);

    if (BusApb(Address))
        return 1 + 2 * Stm32.Rcc.ApbDivider;

    return 2;
}

static void
Stm32Line(cortexm* Cpu, uint32_t Irq, bool Level)
{
    uint32_t Exception = 16 + Irq;

    if (Level && !Cpu->Active[Exception] && !Cpu->Pending[Exception])
        CortexmPend(Cpu, Exception);
}

static bool
Stm32DmaReady(stm32_gpdma_channel* Channel, uint32_t Address)
{
    uint32_t Target = BusTarget(Address);
    if (Stm32.DmaBus & Target)
        return false;

    Stm32.DmaBus |= Target;
    if (!Channel->Wait)
        Channel->Wait = BusDmaCycles(Address);

    return !--Channel->Wait;
}

static void
Stm32DmaLink(stm32_gpdma_channel* Channel, bool TwoD)
{
    Channel->Link   = (Channel->Lbar & 0xFFFF0000) | (Channel->Llr & 0xFFFC);
    Channel->Update = Channel->Llr & (TwoD ? 0xFE010000 : 0xF8010000);
    Channel->Llr    = 0;
}

static void
Stm32DmaLoad(cortexm* Cpu, stm32_gpdma_channel* Channel)
{
    if (!Stm32DmaReady(Channel, Channel->Link))
        return;

    uint32_t* Targets[8]{&Channel->Tr1, &Channel->Tr2, &Channel->Br1, &Channel->Sar,
                         &Channel->Dar, &Channel->Tr3, &Channel->Br2, &Channel->Llr};
    uint32_t Index = 31 - BitScanReverse32(Channel->Update);
    Channel->Update &= ~(0x80000000u >> Index);
    *Targets[MIN(Index, 7u)] = BusRead(Cpu, Channel->Link, 4);
    Channel->Link += 4;

    if (!Channel->Update) {
        Channel->Block = Channel->Br1 & 0xFFFF;

        if (!Channel->Start && (Channel->Cr & GPDMA_CR_LSM))
            Channel->Cr &= ~GPDMA_CR_EN;

        Channel->Start = false;
    }
}

static bool
Stm32DmaRequest(cortexm* Cpu, stm32_gpdma_channel* Channel)
{
    if (Channel->Tr2 & GPDMA_TR2_SWREQ)
        return true;

    switch (Channel->Tr2 & 0xFF) {
        case STM32_REQ_TIM6: {
            return Stm32.Tim6.Request;
        } break;

        case STM32_REQ_TIM7: {
            return Stm32.Tim7.Request;
        } break;
    }

    CortexmHalt(Cpu, "gpdma: request %u is not emulated", Channel->Tr2 & 0xFF);
    return false;
}

static void
Stm32DmaChannel(cortexm* Cpu, stm32_gpdma_channel* Channel, bool TwoD)
{
    if (!(Channel->Cr & GPDMA_CR_EN) || (Channel->Cr & GPDMA_CR_SUSP))
        return;

    if (Channel->Delay) {
        --Channel->Delay;
        return;
    }

    if (Channel->Start && !Channel->Update) {
        if (Channel->Br1 & 0xFFFF) {
            Channel->Start = false;
        } else {
            Stm32DmaLink(Channel, TwoD);
        }
    }

    if (Channel->Update) {
        Stm32DmaLoad(Cpu, Channel);
        return;
    }

    if (!(Channel->Br1 & 0xFFFF)) {
        Channel->Flags |= GPDMA_USEF;
        Channel->Cr    &= ~GPDMA_CR_EN;
        return;
    }

    if (!Channel->Beats) {
        if (!Stm32DmaRequest(Cpu, Channel))
            return;

        Channel->Beats = ((Channel->Tr1 >> 4) & 0x3F) + 1;
    }

    uint32_t Width = 1u << (Channel->Tr1 & 3);
    if (((Channel->Tr1 >> 16) & 3) != (Channel->Tr1 & 3) || (Channel->Br1 & 0xFFFF) % Width) {
        CortexmHalt(Cpu, "gpdma: tr1 %08x br1 %08x is not emulated", Channel->Tr1, Channel->Br1);
        return;
    }

    if (!Channel->Writing) {
        if (!Stm32DmaReady(Channel, Channel->Sar))
            return;

        Channel->Value   = BusRead(Cpu, Channel->Sar, Width);
        Channel->Writing = true;

        if (Channel->Tr1 & (1u << 3))
            Channel->Sar += Width;

        return;
    }

    if (!Stm32DmaReady(Channel, Channel->Dar))
        return;

    BusWrite(Cpu, Channel->Dar, Channel->Value, Width);
    Channel->Writing = false;
    --Channel->Beats;

    if (Channel->Tr1 & (1u << 19))
        Channel->Dar += Width;

    uint32_t Half = Channel->Block / 2;
    uint32_t Left = (Channel->Br1 & 0xFFFF) - Width;
    Channel->Br1 = (Channel->Br1 & ~0xFFFFu) | Left;

    if (Left + Width > Half && Left <= Half)
        Channel->Flags |= GPDMA_HTF;

    if (Left)
        return;

    Channel->Beats = 0;
    if ((Channel->Tr2 >> 30) != 3 || !Channel->Llr)
        Channel->Flags |= GPDMA_TCF;

    if (Channel->Llr) {
        Stm32DmaLink(Channel, TwoD);
    } else {
        Channel->Cr &= ~GPDMA_CR_EN;
    }
}

static void
BusTick(cortexm* Cpu)
{
    if (Stm32.Icache.Busy && !--Stm32.Icache.Busy)
        Stm32.Icache.Flags |= 2;

    Stm32Line(Cpu, STM32_IRQ_ICACHE, Stm32.Icache.Flags & Stm32.Icache.Ier);

    if (++Stm32.TimerPhase >= Stm32.Rcc.TimerDivider) {
        Stm32.TimerPhase = 0;

        if (Stm32Clocked(STM32_TIM6))
            TimTick(&Stm32.Tim6);

        if (Stm32Clocked(STM32_TIM7))
            TimTick(&Stm32.Tim7);
    }

    Cpu->BusCycle = Cpu->Cycles;
    Stm32.DmaBus = 0;
    for (uint32_t dma = 0; dma < 2; ++dma) {
        stm32_gpdma* Controller = Stm32.Gpdma + dma;
        if (!Controller->Active || !Stm32Clocked(STM32_GPDMA1 + dma))
            continue;

        for (uint32_t mask = Controller->Active; mask; mask &= mask - 1) {
            uint32_t I = BitScanForward32(mask);
            stm32_gpdma_channel* Channel = Controller->Channels + I;
            Stm32DmaChannel(Cpu, Channel, I >= 6);
            bool Line = GpdmaLine(Channel);
            Stm32Line(Cpu, (dma ? STM32_IRQ_GPDMA2 : STM32_IRQ_GPDMA1) + I, Line);

            if (!(Channel->Cr & GPDMA_CR_EN) && !Line)
                Controller->Active &= ~(1u << I);
        }
    }

    Stm32.Tim6.Request = false;
    Stm32.Tim7.Request = false;

    IwdgTick(Cpu, &Stm32.Iwdg, Stm32.Rcc.Hclk);

    Stm32Line(Cpu, STM32_IRQ_TIM6, TimLine(&Stm32.Tim6));
    Stm32Line(Cpu, STM32_IRQ_TIM7, TimLine(&Stm32.Tim7));
    Stm32Line(Cpu, STM32_IRQ_IWDG, IwdgLine(&Stm32.Iwdg));
}

static bool
BusBusy(cortexm* Cpu)
{
    bool Busy = Stm32.Iwdg.Running || (Stm32.Icache.Busy && (Stm32.Icache.Ier & 2));

    Busy |= Stm32Clocked(STM32_TIM6) && (Stm32.Tim6.Cr1 & TIM_CR1_CEN);
    Busy |= Stm32Clocked(STM32_TIM7) && (Stm32.Tim7.Cr1 & TIM_CR1_CEN);

    return Busy || Stm32.Gpdma[0].Active || Stm32.Gpdma[1].Active;
}

static bool
BusDmaStarting()
{
    for (uint32_t dma = 0; dma < 2; ++dma) {
        stm32_gpdma* Controller = Stm32.Gpdma + dma;

        for (uint32_t i = 0; i < GPDMA_CHANNELS; ++i) {
            stm32_gpdma_channel* Channel = Controller->Channels + i;
            if ((Channel->Cr & GPDMA_CR_EN) && Channel->Delay)
                return true;
        }
    }

    return false;
}

static void
BusSkipSleep(cortexm* Cpu, uint64_t Target)
{
    if (Cpu->Stall || Cpu->PendingCount || Cpu->Halted || (Cpu->SystCsr & 1) ||
        Stm32.DmaBus || Stm32.Icache.Busy || Stm32.Iwdg.Running || BusDmaStarting())
        return;

    bool Tim6 = Stm32Clocked(STM32_TIM6) && (Stm32.Tim6.Cr1 & TIM_CR1_CEN);
    bool Tim7 = Stm32Clocked(STM32_TIM7) && (Stm32.Tim7.Cr1 & TIM_CR1_CEN);
    if (!Tim6 && !Tim7)
        return;

    uint64_t Update = Tim6 ? TimUntilUpdate(&Stm32.Tim6) : UINT64_MAX;
    if (Tim7) {
        uint64_t Next = TimUntilUpdate(&Stm32.Tim7);
        Update = MIN(Update, Next);
    }

    uint32_t Divider = Stm32.Rcc.TimerDivider;
    uint64_t Quiet = Update * Divider - Stm32.TimerPhase - 1;
    uint64_t Skip = MIN(Target - Cpu->Cycles, Quiet);
    uint64_t Phase = Stm32.TimerPhase + Skip;
    uint64_t Ticks = Phase / Divider;
    Stm32.TimerPhase = (uint32_t)(Phase % Divider);
    Cpu->Cycles += Skip;

    if (Tim6)
        TimSkip(&Stm32.Tim6, Ticks);

    if (Tim7)
        TimSkip(&Stm32.Tim7, Ticks);
}
