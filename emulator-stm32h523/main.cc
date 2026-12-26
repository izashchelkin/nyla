static byteview McuElf{};

static bool
McuLoad(alloc* Alloc, const char* Path)
{
    RewindAlloc(Alloc);
    Stm32Reset();

    byteview Bytes{};
    if (!AssetRead(Alloc, Path, 8, &Bytes)) {
        LOG("mcu: cannot read %s", Path);
        return false;
    }

    if (!ElfLoad(Bytes))
        return false;

    McuElf = Bytes;

    CortexmReset(&Stm32.Cpu, STM32_FLASH_BASE);
    return true;
}

struct mcu_pace
{
    uint64_t Micros;
    uint64_t Cycles;
    uint32_t Hclk;
};

static uint64_t
McuPaceTarget(mcu_pace* Pace)
{
    uint64_t Now = GetMonoTimeMicros();
    uint64_t Cycles = Stm32.Cpu.Cycles;
    uint32_t Hclk = Stm32.Rcc.Hclk;

    if (Pace->Hclk != Hclk || Cycles < Pace->Cycles) {
        Pace->Micros = Now;
        Pace->Cycles = Cycles;
        Pace->Hclk   = Hclk;
    }

    uint64_t Target = Pace->Cycles + (Now - Pace->Micros) * Hclk / 1000000;
    if (Target > Cycles + Hclk / 10) {
        Pace->Micros = Now - 100000;
        Pace->Cycles = Cycles;
        Target = Cycles + Hclk / 10;
    }

    return Target;
}

static bool
McuRun(uint64_t Cycles, bool Realtime)
{
    cortexm* Cpu = &Stm32.Cpu;
    mcu_pace Pace{};

    while (!Cpu->Halted && Cpu->Cycles < Cycles) {
        uint64_t Target = Realtime ? MinU64(McuPaceTarget(&Pace), Cycles) : Cycles;
        if (Cpu->Cycles >= Target) {
            SleepMicros(1000);
            continue;
        }

        while (!Cpu->Halted && Cpu->Cycles < Target) {
            CortexmStep(Cpu);

            if (Cpu->Sleeping)
                BusSkipSleep(Cpu, Target);
        }
    }

    return Cpu->Halted;
}

static void
McuConnect(const char* Port, const char* Path)
{
    uint32_t Index = (uint32_t)(Port[0] | 0x20) - 'a';
    ASSERT_ALWAYS(Index < STM32_GPIO_COUNT && !Port[1], "mcu: unknown gpio port %s", Port);

    if (!strcmp(Path, "-")) {
        StdioBinary(stdout);
        GpioPorts[Index] = stdout;
        return;
    }

    GpioPorts[Index] = fopen(Path, "wb");
    ASSERT_ALWAYS(GpioPorts[Index], "mcu: cannot open %s", Path);
}
