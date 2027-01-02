#define ICACHE_EN       (1u << 0)
#define ICACHE_INV      (1u << 1)
#define ICACHE_WAYSEL   (1u << 2)
#define ICACHE_HITMEN   (1u << 16)
#define ICACHE_MISSMEN  (1u << 17)
#define ICACHE_HITMRST  (1u << 18)
#define ICACHE_MISSMRST (1u << 19)
#define ICACHE_SETS     256

struct stm32_icache
{
    uint32_t Cr;
    uint32_t Ier;
    uint32_t Flags;
    uint32_t Busy;
    uint32_t Hits;
    uint32_t Misses;
    uint32_t Tags[ICACHE_SETS * 2];
    uint8_t  Victim[ICACHE_SETS];
};

static void
IcacheInvalidate(stm32_icache* Cache)
{
    Cache->Busy = ICACHE_SETS;
    memset(Cache->Tags, 0, sizeof(Cache->Tags));
    memset(Cache->Victim, 0, sizeof(Cache->Victim));
}

static bool
IcacheAccess(stm32_icache* Cache, uint32_t Line)
{
    if (!(Cache->Cr & ICACHE_EN) || Cache->Busy)
        return false;

    uint32_t Set = Line % ICACHE_SETS;
    uint32_t Index = Line % (2 * ICACHE_SETS);
    if (Cache->Cr & ICACHE_WAYSEL) {
        uint32_t Way = Cache->Victim[Set];
        if (Cache->Tags[Set] == Line) {
            Way = 0;
        } else if (Cache->Tags[Set + ICACHE_SETS] == Line) {
            Way = 1;
        }

        Index = Set + Way * ICACHE_SETS;
        Cache->Victim[Set] = (uint8_t)(Way ^ 1);
    }

    if (Cache->Tags[Index] == Line) {
        if ((Cache->Cr & (ICACHE_HITMEN | ICACHE_HITMRST)) == ICACHE_HITMEN && Cache->Hits != UINT32_MAX)
            ++Cache->Hits;

        return true;
    }

    Cache->Tags[Index] = Line;
    if ((Cache->Cr & (ICACHE_MISSMEN | ICACHE_MISSMRST)) == ICACHE_MISSMEN && Cache->Misses != UINT16_MAX)
        ++Cache->Misses;

    return false;
}

static uint32_t
IcacheRead(cortexm* Cpu, stm32_icache* Cache, uint32_t Offset)
{
    switch (Offset) {
        case 0x00: {
            return Cache->Cr;
        } break;

        case 0x04: {
            return Cache->Flags | (Cache->Busy != 0);
        } break;

        case 0x08: {
            return Cache->Ier;
        } break;

        case 0x0C: {
            return 0;
        } break;

        case 0x10: {
            return Cache->Hits;
        } break;

        case 0x14: {
            return Cache->Misses;
        } break;
    }

    CortexmHalt(Cpu, "icache: read of unknown register %03x", Offset);
    return 0;
}

static void
IcacheWrite(cortexm* Cpu, stm32_icache* Cache, uint32_t Offset, uint32_t Value, uint32_t Mask)
{
    switch (Offset) {
        case 0x00: {
            bool Enabled = Cache->Cr & ICACHE_EN;
            Stm32Merge(&Cache->Cr, Value, Mask & (Enabled ? 0xF0001 : 0xF0005));

            if ((Value & Mask & ICACHE_INV) || (Enabled && !(Cache->Cr & ICACHE_EN)))
                IcacheInvalidate(Cache);

            if (Cache->Cr & ICACHE_HITMRST)
                Cache->Hits = 0;

            if (Cache->Cr & ICACHE_MISSMRST)
                Cache->Misses = 0;
        } break;

        case 0x04:
        case 0x10:
        case 0x14: {
        } break;

        case 0x08: {
            Stm32Merge(&Cache->Ier, Value, Mask & 6);
        } break;

        case 0x0C: {
            Cache->Flags &= ~(Value & Mask & 6);
        } break;

        default: {
            CortexmHalt(Cpu, "icache: write of unknown register %03x", Offset);
        } break;
    }
}
