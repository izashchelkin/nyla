struct stm32_crc
{
    uint32_t Dr;
    uint32_t Idr;
    uint32_t Cr;
    uint32_t Init;
    uint32_t Pol;
};

static void
CrcReset(stm32_crc* Crc)
{
    memset(Crc, 0, sizeof(*Crc));

    Crc->Dr   = 0xFFFFFFFF;
    Crc->Init = 0xFFFFFFFF;
    Crc->Pol  = 0x04C11DB7;
}

static uint32_t
CrcBits(stm32_crc* Crc)
{
    uint32_t Sizes[4]{32, 16, 8, 7};

    return Sizes[(Crc->Cr >> 3) & 3];
}

static uint32_t
CrcReverse(uint32_t Value, uint32_t Bits)
{
    uint32_t Result = 0;

    for (uint32_t i = 0; i < Bits; ++i)
        Result |= ((Value >> i) & 1) << (Bits - 1 - i);

    return Result;
}

static uint32_t
CrcMask(uint32_t Bits)
{
    return Bits == 32 ? 0xFFFFFFFF : (1u << Bits) - 1;
}

static uint32_t
CrcDr(stm32_crc* Crc)
{
    uint32_t Bits = CrcBits(Crc);

    if (Crc->Cr & (1u << 7))
        return CrcReverse(Crc->Dr, Bits);

    return Crc->Dr & CrcMask(Bits);
}

static void
CrcFeed(stm32_crc* Crc, uint32_t Data, uint32_t Size)
{
    uint32_t Units[4]{0, 8, 16, 32};
    uint32_t Unit = MIN(Units[(Crc->Cr >> 5) & 3], Size);

    if (Unit) {
        uint32_t Reversed = 0;

        for (uint32_t at = 0; at < Size; at += Unit)
            Reversed |= CrcReverse((Data >> at) & CrcMask(Unit), Unit) << at;

        Data = Reversed;
    }

    uint32_t Bits = CrcBits(Crc);
    uint32_t Mask = CrcMask(Bits);
    uint32_t Value = Crc->Dr & Mask;

    for (uint32_t i = Size; i; --i) {
        uint32_t Bit = ((Value >> (Bits - 1)) ^ (Data >> (i - 1))) & 1;
        Value = (Value << 1) & Mask;

        if (Bit)
            Value ^= Crc->Pol & Mask;
    }

    Crc->Dr = Value;
}

static uint32_t
CrcRead(cortexm* Cpu, stm32_crc* Crc, uint32_t Offset)
{
    switch (Offset) {
        case 0x00: {
            return CrcDr(Crc);
        } break;

        case 0x04: {
            return Crc->Idr;
        } break;

        case 0x08: {
            return Crc->Cr;
        } break;

        case 0x10: {
            return Crc->Init;
        } break;

        case 0x14: {
            return Crc->Pol;
        } break;
    }

    CortexmHalt(Cpu, "crc: read of unknown register %03x", Offset);
    return 0;
}

static void
CrcWrite(cortexm* Cpu, stm32_crc* Crc, uint32_t Offset, uint32_t Value, uint32_t Mask)
{
    switch (Offset) {
        case 0x00: {
            uint32_t Shift = BitScanForward32(Mask);
            uint32_t Size = BitScanReverse32(Mask) - Shift + 1;
            CrcFeed(Crc, (Value & Mask) >> Shift, Size);
        } break;

        case 0x04: {
            Stm32Merge(&Crc->Idr, Value, Mask);
        } break;

        case 0x08: {
            Stm32Merge(&Crc->Cr, Value, Mask & 0xF8);

            if (Value & Mask & 1)
                Crc->Dr = Crc->Init;
        } break;

        case 0x10: {
            Stm32Merge(&Crc->Init, Value, Mask);
        } break;

        case 0x14: {
            Stm32Merge(&Crc->Pol, Value, Mask);
        } break;

        default: {
            CortexmHalt(Cpu, "crc: write of unknown register %03x = %08x", Offset, Value);
        } break;
    }
}
