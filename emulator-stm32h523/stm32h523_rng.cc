#define RNG_CR 0x00
#define RNG_SR 0x04
#define RNG_DR 0x08

#define RNG_ENABLE  (1u << 2)
#define RNG_CONDRST (1u << 30)
#define RNG_READY   (1u << 0)

struct stm32_rng
{
    uint32_t Cr;
    uint64_t State;
};

static void
RngReset(stm32_rng* Rng)
{
    Rng->Cr    = 0;
    Rng->State = 0;
}

static bool
RngRunning(cortexm* Cpu, stm32_rng* Rng, bool Hsi48)
{
    if (!(Rng->Cr & RNG_ENABLE) || (Rng->Cr & RNG_CONDRST))
        return false;

    if (!Hsi48) {
        CortexmHalt(Cpu, "rng: enabled with hsi48 off");
        return false;
    }

    return true;
}

static uint32_t
RngNext(stm32_rng* Rng)
{
    Rng->State += 0x9E3779B97F4A7C15ull;

    uint64_t Value = Rng->State;
    Value = (Value ^ (Value >> 30)) * 0xBF58476D1CE4E5B9ull;
    Value = (Value ^ (Value >> 27)) * 0x94D049BB133111EBull;
    return (uint32_t)((Value ^ (Value >> 31)) >> 32);
}

static uint32_t
RngRead(cortexm* Cpu, stm32_rng* Rng, uint32_t Offset, bool Hsi48)
{
    switch (Offset) {
        case RNG_CR: {
            return Rng->Cr;
        } break;

        case RNG_SR: {
            return RngRunning(Cpu, Rng, Hsi48) ? RNG_READY : 0;
        } break;

        case RNG_DR: {
            return RngRunning(Cpu, Rng, Hsi48) ? RngNext(Rng) : 0;
        } break;
    }

    CortexmHalt(Cpu, "rng: read of unknown register %03x", Offset);
    return 0;
}

static void
RngWrite(cortexm* Cpu, stm32_rng* Rng, uint32_t Offset, uint32_t Value, uint32_t Mask)
{
    switch (Offset) {
        case RNG_CR: {
            Stm32Merge(&Rng->Cr, Value, Mask);
        } break;

        case RNG_SR: {
        } break;

        default: {
            CortexmHalt(Cpu, "rng: write of unknown register %03x = %08x", Offset, Value);
        } break;
    }
}
