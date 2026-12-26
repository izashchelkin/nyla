#define GPDMA_CHANNELS 8
#define GPDMA_START    10

#define GPDMA_CR_EN    (1u << 0)
#define GPDMA_CR_RESET (1u << 1)
#define GPDMA_CR_SUSP  (1u << 2)
#define GPDMA_CR_LSM   (1u << 16)

#define GPDMA_TCF   (1u << 8)
#define GPDMA_HTF   (1u << 9)
#define GPDMA_USEF  (1u << 12)
#define GPDMA_SUSPF (1u << 13)
#define GPDMA_FLAGS 0x7F00u

#define GPDMA_TR2_SWREQ (1u << 9)

struct stm32_gpdma_channel
{
    uint32_t Lbar;
    uint32_t Flags;
    uint32_t Cr;
    uint32_t Tr1;
    uint32_t Tr2;
    uint32_t Br1;
    uint32_t Sar;
    uint32_t Dar;
    uint32_t Tr3;
    uint32_t Br2;
    uint32_t Llr;
    uint32_t Block;
    uint32_t Link;
    uint32_t Update;
    uint32_t Wait;
    uint32_t Delay;
    uint32_t Beats;
    uint32_t Value;
    bool     Writing;
    bool     Start;
};

struct stm32_gpdma
{
    uint32_t            Seccfgr;
    uint32_t            Privcfgr;
    uint32_t            Rcfglockr;
    uint32_t            Active;
    stm32_gpdma_channel Channels[GPDMA_CHANNELS];
};

static void
GpdmaReset(stm32_gpdma* Gpdma)
{
    memset(Gpdma, 0, sizeof(*Gpdma));
}

static bool
GpdmaLine(stm32_gpdma_channel* Channel)
{
    return Channel->Flags & Channel->Cr & GPDMA_FLAGS;
}

static uint32_t
GpdmaMisr(stm32_gpdma* Gpdma)
{
    uint32_t Misr = 0;

    for (uint32_t i = 0; i < GPDMA_CHANNELS; ++i)
        Misr |= (uint32_t)GpdmaLine(Gpdma->Channels + i) << i;

    return Misr;
}

static uint32_t
GpdmaRead(cortexm* Cpu, stm32_gpdma* Gpdma, uint32_t Offset)
{
    switch (Offset) {
        case 0x00: {
            return Gpdma->Seccfgr;
        } break;

        case 0x04: {
            return Gpdma->Privcfgr;
        } break;

        case 0x08: {
            return Gpdma->Rcfglockr;
        } break;

        case 0x0C:
        case 0x10: {
            return GpdmaMisr(Gpdma);
        } break;
    }

    uint32_t Index = (Offset - 0x50) / 0x80;
    if (Offset < 0x50 || Index >= GPDMA_CHANNELS) {
        CortexmHalt(Cpu, "gpdma: read of unknown register %03x", Offset);
        return 0;
    }

    stm32_gpdma_channel* Channel = Gpdma->Channels + Index;

    switch ((Offset - 0x50) % 0x80) {
        case 0x00: {
            return Channel->Lbar;
        } break;

        case 0x0C: {
            return 0;
        } break;

        case 0x10: {
            return Channel->Flags | !(Channel->Cr & GPDMA_CR_EN);
        } break;

        case 0x14: {
            return Channel->Cr;
        } break;

        case 0x40: {
            return Channel->Tr1;
        } break;

        case 0x44: {
            return Channel->Tr2;
        } break;

        case 0x48: {
            return Channel->Br1;
        } break;

        case 0x4C: {
            return Channel->Sar;
        } break;

        case 0x50: {
            return Channel->Dar;
        } break;

        case 0x54: {
            return Channel->Tr3;
        } break;

        case 0x58: {
            return Channel->Br2;
        } break;

        case 0x7C: {
            return Channel->Llr;
        } break;
    }

    CortexmHalt(Cpu, "gpdma: read of unknown register %03x", Offset);
    return 0;
}

static void
GpdmaWriteCr(stm32_gpdma_channel* Channel, uint32_t Value, uint32_t Mask)
{
    if (Value & Mask & GPDMA_CR_RESET) {
        Channel->Cr      = 0;
        Channel->Flags   = 0;
        Channel->Update  = 0;
        Channel->Wait    = 0;
        Channel->Delay   = 0;
        Channel->Beats   = 0;
        Channel->Writing = false;
        Channel->Start   = false;
        return;
    }

    bool Enabled = Channel->Cr & GPDMA_CR_EN;
    Stm32Merge(&Channel->Cr, Value, Mask & 0x00C37F05);

    if (Enabled) {
        Channel->Cr |= GPDMA_CR_EN;
    } else if (Channel->Cr & GPDMA_CR_EN) {
        Channel->Start = true;
        Channel->Delay = GPDMA_START;
    }

    if ((Channel->Cr & GPDMA_CR_SUSP) && Enabled)
        Channel->Flags |= GPDMA_SUSPF;
}

static void
GpdmaWrite(cortexm* Cpu, stm32_gpdma* Gpdma, uint32_t Offset, uint32_t Value, uint32_t Mask)
{
    switch (Offset) {
        case 0x00: {
            Stm32Merge(&Gpdma->Seccfgr, Value, Mask & 0xFF);
            return;
        } break;

        case 0x04: {
            Stm32Merge(&Gpdma->Privcfgr, Value, Mask & 0xFF);
            return;
        } break;

        case 0x08: {
            Gpdma->Rcfglockr |= Value & Mask & 0xFF;
            return;
        } break;
    }

    uint32_t Index = (Offset - 0x50) / 0x80;
    if (Offset < 0x50 || Index >= GPDMA_CHANNELS) {
        CortexmHalt(Cpu, "gpdma: write of unknown register %03x = %08x", Offset, Value);
        return;
    }

    stm32_gpdma_channel* Channel = Gpdma->Channels + Index;

    switch ((Offset - 0x50) % 0x80) {
        case 0x00: {
            Stm32Merge(&Channel->Lbar, Value, Mask & 0xFFFF0000);
        } break;

        case 0x0C: {
            Channel->Flags &= ~(Value & Mask & GPDMA_FLAGS);
        } break;

        case 0x10: {
        } break;

        case 0x14: {
            GpdmaWriteCr(Channel, Value, Mask);
            Gpdma->Active |= 1u << Index;
        } break;

        case 0x40: {
            Stm32Merge(&Channel->Tr1, Value, Mask);
        } break;

        case 0x44: {
            Stm32Merge(&Channel->Tr2, Value, Mask);
        } break;

        case 0x48: {
            Stm32Merge(&Channel->Br1, Value, Mask);
            Channel->Block = Channel->Br1 & 0xFFFF;
        } break;

        case 0x4C: {
            Stm32Merge(&Channel->Sar, Value, Mask);
        } break;

        case 0x50: {
            Stm32Merge(&Channel->Dar, Value, Mask);
        } break;

        case 0x54: {
            Stm32Merge(&Channel->Tr3, Value, Mask);
        } break;

        case 0x58: {
            Stm32Merge(&Channel->Br2, Value, Mask);
        } break;

        case 0x7C: {
            Stm32Merge(&Channel->Llr, Value, Mask & 0xFE01FFFC);
        } break;

        default: {
            CortexmHalt(Cpu, "gpdma: write of unknown register %03x = %08x", Offset, Value);
        } break;
    }
}
