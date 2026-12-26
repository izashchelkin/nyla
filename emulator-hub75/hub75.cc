#define HUB75_HEIGHT    64
#define HUB75_HALF      32
#define HUB75_MAX_WIDTH 128

#define HUB75_A     0
#define HUB75_C     1
#define HUB75_CLK   2
#define HUB75_B1    3
#define HUB75_G1    4
#define HUB75_R1    5
#define HUB75_B0    6
#define HUB75_G0    7
#define HUB75_R0    8
#define HUB75_OE    10
#define HUB75_LATCH 12
#define HUB75_D     13
#define HUB75_B     14
#define HUB75_E     15

#define HUB75_DATA (0x3Fu << HUB75_B1)

struct hub75_shift
{
    uint64_t Lo;
    uint64_t Hi;
};

struct hub75_decoder
{
    uint32_t    Width;
    uint64_t    Period;
    uint64_t    Seen;
    hub75_shift Shift[6];
    hub75_shift Latch[6];
    uint16_t    Previous;
    uint32_t    Clocks;
    uint32_t    Row;
    uint32_t    Run;
    uint32_t*   On;
    uint32_t    Enabled[HUB75_HALF];
    uint32_t    UnstableClocks;
    uint32_t    BadLatches;
};

static uint8_t Hub75Channels[6] = {HUB75_R0, HUB75_G0, HUB75_B0, HUB75_R1, HUB75_G1, HUB75_B1};

static bool
Hub75Get(uint16_t Sample, uint32_t Pin)
{
    return (Sample >> Pin) & 1;
}

static void
Hub75Shift(hub75_shift* Shift, bool In)
{
    Shift->Hi = (Shift->Hi << 1) | (Shift->Lo >> 63);
    Shift->Lo = (Shift->Lo << 1) | (uint64_t)In;
}

static uint32_t
Hub75Latched(hub75_shift* Shift, uint32_t Bit)
{
    if (Bit < 64)
        return (Shift->Lo >> Bit) & 1;

    return (Shift->Hi >> (Bit - 64)) & 1;
}

static void
Hub75Flush(hub75_decoder* Decoder)
{
    uint32_t Run = Decoder->Run;
    if (!Run)
        return;

    uint32_t Width = Decoder->Width;
    Decoder->Enabled[Decoder->Row] += Run;
    Decoder->Run = 0;

    for (uint32_t X = 0; X < Width; ++X) {
        uint32_t Bit = Width - 1 - X;
        uint32_t* Top = Decoder->On + ((uint64_t)Decoder->Row * Width + X) * 3;
        uint32_t* Bottom = Top + (uint64_t)HUB75_HALF * Width * 3;

        for (uint32_t C = 0; C < 3; ++C) {
            Top[C] += Run * Hub75Latched(Decoder->Latch + C, Bit);
            Bottom[C] += Run * Hub75Latched(Decoder->Latch + 3 + C, Bit);
        }
    }
}

static bool
Hub75Feed(hub75_decoder* Decoder, uint16_t Sample)
{
    uint16_t Previous = Decoder->Previous;
    uint16_t Rising = Sample & ~Previous;
    Decoder->Previous = Sample;

    if (Hub75Get(Rising, HUB75_CLK)) {
        if ((Sample ^ Previous) & HUB75_DATA)
            ++Decoder->UnstableClocks;

        for (uint32_t C = 0; C < 6; ++C)
            Hub75Shift(Decoder->Shift + C, Hub75Get(Sample, Hub75Channels[C]));

        ++Decoder->Clocks;
    }

    if (Hub75Get(Rising, HUB75_LATCH)) {
        if (Decoder->Clocks != Decoder->Width)
            ++Decoder->BadLatches;

        Hub75Flush(Decoder);
        memcpy(Decoder->Latch, Decoder->Shift, sizeof(Decoder->Latch));
        Decoder->Clocks = 0;
    }

    if (!Hub75Get(Sample, HUB75_OE)) {
        uint32_t Row = (uint32_t)Hub75Get(Sample, HUB75_A) | (uint32_t)Hub75Get(Sample, HUB75_B) << 1 | (uint32_t)Hub75Get(Sample, HUB75_C) << 2 |
            (uint32_t)Hub75Get(Sample, HUB75_D) << 3 | (uint32_t)Hub75Get(Sample, HUB75_E) << 4;

        if (Row != Decoder->Row) {
            Hub75Flush(Decoder);
            Decoder->Row = Row;
        }

        ++Decoder->Run;
    }

    return ++Decoder->Seen == Decoder->Period;
}

static void
Hub75Resolve(hub75_decoder* Decoder, uint8_t* Rgb)
{
    uint32_t Width = Decoder->Width;
    Hub75Flush(Decoder);

    for (uint32_t Y = 0; Y < HUB75_HEIGHT; ++Y) {
        uint32_t Enabled = Decoder->Enabled[Y % HUB75_HALF];

        for (uint32_t I = 0; I < Width * 3; ++I) {
            uint64_t At = (uint64_t)Y * Width * 3 + I;
            Rgb[At] = Enabled ? (uint8_t)MIN(255u, (Decoder->On[At] * 255 + Enabled / 2) / Enabled) : 0;
        }
    }

    memset(Decoder->On, 0, (uint64_t)Width * HUB75_HEIGHT * 3 * sizeof(uint32_t));
    memset(Decoder->Enabled, 0, sizeof(Decoder->Enabled));
    Decoder->Seen = 0;
}
