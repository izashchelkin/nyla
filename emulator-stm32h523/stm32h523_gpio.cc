#define STM32_GPIO_COUNT 9
#define STM32_GPIOB_PINS 0xF7FF

struct stm32_gpio
{
    uint32_t Moder;
    uint32_t Otyper;
    uint32_t Ospeedr;
    uint32_t Pupdr;
    uint32_t Odr;
    uint32_t Lckr;
    uint32_t Afrl;
    uint32_t Afrh;
    uint32_t Hslvr;
    uint32_t Seccfgr;
    uint32_t Input;
    uint32_t Pins;
    uint32_t ModeMask;
    uint32_t AflMask;
    uint32_t AfhMask;
    uint32_t Last;
    uint64_t Changed;
};

static FILE* GpioPorts[STM32_GPIO_COUNT];

static uint32_t
GpioFields(uint32_t Pins, uint32_t First, uint32_t Width)
{
    uint32_t Mask = 0;

    for (uint32_t pin = 0; pin * Width < 32; ++pin) {
        if ((Pins >> (First + pin)) & 1)
            Mask |= ((1u << Width) - 1) << (pin * Width);
    }

    return Mask;
}

static void
GpioReset(stm32_gpio* Gpio, uint32_t Port)
{
    memset(Gpio, 0, sizeof(*Gpio));

    Gpio->Moder   = 0xFFFFFFFF;
    Gpio->Seccfgr = 0xFFFF;

    if (Port == 0) {
        Gpio->Moder   = 0xABFFFFFF;
        Gpio->Ospeedr = 0x0C000000;
        Gpio->Pupdr   = 0x64000000;
    }

    if (Port == 1) {
        Gpio->Moder   = 0xFFFFFEBF;
        Gpio->Ospeedr = 0x000000C0;
        Gpio->Pupdr   = 0x00000100;
    }

    Gpio->Pins     = Port == 1 ? STM32_GPIOB_PINS : 0xFFFF;
    Gpio->ModeMask = GpioFields(Gpio->Pins, 0, 2);
    Gpio->AflMask  = GpioFields(Gpio->Pins, 0, 4);
    Gpio->AfhMask  = GpioFields(Gpio->Pins, 8, 4);
    Gpio->Moder   &= Gpio->ModeMask;
    Gpio->Seccfgr &= Gpio->Pins;
}

static uint32_t
GpioOutputs(stm32_gpio* Gpio)
{
    uint32_t Outputs = 0;

    for (uint32_t pin = 0; pin < 16; ++pin) {
        if (((Gpio->Moder >> (pin * 2)) & 3) == 1)
            Outputs |= 1u << pin;
    }

    return Outputs;
}

static uint32_t
GpioIdr(stm32_gpio* Gpio, uint32_t Odr)
{
    uint32_t Outputs = GpioOutputs(Gpio);
    uint32_t Pulled = 0;

    for (uint32_t pin = 0; pin < 16; ++pin) {
        if (((Gpio->Pupdr >> (pin * 2)) & 3) == 1)
            Pulled |= 1u << pin;
    }

    return (Odr & Outputs) | ((Gpio->Input | Pulled) & ~Outputs & Gpio->Pins);
}

static void
GpioSetOdr(cortexm* Cpu, stm32_gpio* Gpio, uint32_t Port, uint32_t Odr)
{
    if (Cpu->BusCycle >= Gpio->Changed + 2)
        Gpio->Last = Gpio->Odr;

    Gpio->Changed = Cpu->BusCycle;
    Gpio->Odr     = Odr & Gpio->Pins;

    FILE* File = GpioPorts[Port];
    if (File) {
        uint16_t Sample = (uint16_t)Gpio->Odr;
        fwrite(&Sample, sizeof(Sample), 1, File);
    }
}

static uint32_t
GpioRead(cortexm* Cpu, stm32_gpio* Gpio, uint32_t Offset)
{
    switch (Offset) {
        case 0x00: {
            return Gpio->Moder;
        } break;

        case 0x04: {
            return Gpio->Otyper;
        } break;

        case 0x08: {
            return Gpio->Ospeedr;
        } break;

        case 0x0C: {
            return Gpio->Pupdr;
        } break;

        case 0x10: {
            uint32_t Odr = Cpu->BusCycle < Gpio->Changed + 2 ? Gpio->Last : Gpio->Odr;
            return GpioIdr(Gpio, Odr);
        } break;

        case 0x14: {
            return Gpio->Odr;
        } break;

        case 0x18:
        case 0x28: {
            return 0;
        } break;

        case 0x1C: {
            return Gpio->Lckr;
        } break;

        case 0x20: {
            return Gpio->Afrl;
        } break;

        case 0x24: {
            return Gpio->Afrh;
        } break;

        case 0x2C: {
            return Gpio->Hslvr;
        } break;

        case 0x30: {
            return Gpio->Seccfgr;
        } break;
    }

    CortexmHalt(Cpu, "gpio: read of unknown register %03x", Offset);
    return 0;
}

static void
GpioWrite(cortexm* Cpu, stm32_gpio* Gpio, uint32_t Port, uint32_t Offset, uint32_t Value, uint32_t Mask)
{
    switch (Offset) {
        case 0x00: {
            Stm32Merge(&Gpio->Moder, Value, Mask & Gpio->ModeMask);
        } break;

        case 0x04: {
            Stm32Merge(&Gpio->Otyper, Value, Mask & Gpio->Pins);
        } break;

        case 0x08: {
            Stm32Merge(&Gpio->Ospeedr, Value, Mask & Gpio->ModeMask);
        } break;

        case 0x0C: {
            Stm32Merge(&Gpio->Pupdr, Value, Mask & Gpio->ModeMask);
        } break;

        case 0x10: {
        } break;

        case 0x14: {
            uint32_t Odr = Gpio->Odr;
            Stm32Merge(&Odr, Value, Mask & 0xFFFF);
            GpioSetOdr(Cpu, Gpio, Port, Odr);
        } break;

        case 0x18: {
            uint32_t Bits = Value & Mask;
            GpioSetOdr(Cpu, Gpio, Port, (Gpio->Odr & ~(Bits >> 16)) | (Bits & 0xFFFF));
        } break;

        case 0x1C: {
            Stm32Merge(&Gpio->Lckr, Value, Mask & 0x1FFFF);
        } break;

        case 0x20: {
            Stm32Merge(&Gpio->Afrl, Value, Mask & Gpio->AflMask);
        } break;

        case 0x24: {
            Stm32Merge(&Gpio->Afrh, Value, Mask & Gpio->AfhMask);
        } break;

        case 0x28: {
            GpioSetOdr(Cpu, Gpio, Port, Gpio->Odr & ~(Value & Mask));
        } break;

        case 0x2C: {
            Stm32Merge(&Gpio->Hslvr, Value, Mask & Gpio->Pins);
        } break;

        case 0x30: {
            Stm32Merge(&Gpio->Seccfgr, Value, Mask & Gpio->Pins);
        } break;

        default: {
            CortexmHalt(Cpu, "gpio: write of unknown register %03x = %08x", Offset, Value);
        } break;
    }
}
