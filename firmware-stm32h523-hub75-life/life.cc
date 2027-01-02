#include "commons/includer.cc"

#define PIN_A   0
#define PIN_C   1
#define PIN_CLK 2
#define PIN_B1  3
#define PIN_G1  4
#define PIN_R1  5
#define PIN_B0  6
#define PIN_G0  7
#define PIN_R0  8
#define PIN_OE  10
#define PIN_LAT 12
#define PIN_D   13
#define PIN_B   14
#define PIN_E   15

#define WIDTH   64
#define HEIGHT  64
#define HALF    (HEIGHT / 2)
#define PASSES  4
#define AGES    6
#define SAMPLES ((WIDTH * 2 + 2) * HALF * PASSES)

#define FIELD  512
#define WORDS  (FIELD / 32)
#define BLOCK  16
#define BLOCKS (FIELD / BLOCK)
#define MARGIN 32

struct dma_lli
{
    uint32_t Br1;
    uint32_t Sar;
    uint32_t Llr;
};

static uint8_t Levels[AGES][3] = {{0, 0, 0}, {3, 2, 0}, {3, 1, 0}, {2, 1, 0}, {2, 0, 0}, {1, 0, 0}};

static volatile dma_lli DmaLli;
static uint16_t Streams[2][SAMPLES];
static uint32_t Planes[2][FIELD * WORDS];
static uint32_t Blocks[BLOCKS][BLOCKS];
static uint8_t Ages[2][WIDTH * HEIGHT];
static uint16_t Upper[AGES][PASSES];
static uint16_t Lower[AGES][PASSES];
static uint16_t Addresses[HALF];
static volatile uint32_t Refreshes;

static uint32_t RandomState = 0x2545F491;
static uint32_t Generation;
static uint32_t Quiet;
static uint32_t Watched;
static uint32_t Dead;
static int32_t ViewX = (FIELD - WIDTH) / 2;
static int32_t ViewY = (FIELD - HEIGHT) / 2;
static int32_t VelocityX;
static int32_t VelocityY;
static int32_t TargetX;
static int32_t TargetY;

#define GPDMA1_C0FCR 0x4002005Cu
#define DMA_CFCR_TCF (1u << 8)

static void
DmaHandler()
{
    REG32(GPDMA1_C0FCR) = DMA_CFCR_TCF;
    Refreshes = Refreshes + 1;
}

static void
InitFlash()
{
    #define FLASH_ACR            0x40022000u
    #define ICACHE_CR            0x40030400u
    #define ICACHE_SR            0x40030404u
    #define FLASH_ACR_LATENCY    0x0Fu
    #define FLASH_ACR_WRHIGHFREQ 0x30u
    #define FLASH_ACR_PRFTEN     (1u << 8)
    #define ICACHE_CR_EN         (1u << 0)
    #define ICACHE_SR_BUSYF      (1u << 0)
    REG32(FLASH_ACR) = (REG32(FLASH_ACR) & ~(FLASH_ACR_LATENCY | FLASH_ACR_WRHIGHFREQ)) | FLASH_ACR_PRFTEN | 1;
    while (REG32(ICACHE_SR) & ICACHE_SR_BUSYF) {
    }

    REG32(ICACHE_CR) |= ICACHE_CR_EN;
}

static void
InitTables()
{
    for (uint32_t Age = 0; Age < AGES; ++Age) {
        uint8_t* Level = Levels[Age];
        for (uint32_t Pass = 0; Pass < PASSES; ++Pass) {
            uint16_t R = Level[0] > Pass;
            uint16_t G = Level[1] > Pass;
            uint16_t B = Level[2] > Pass;
            Upper[Age][Pass] = (uint16_t)(R << PIN_R0 | G << PIN_G0 | B << PIN_B0);
            Lower[Age][Pass] = (uint16_t)(R << PIN_R1 | G << PIN_G1 | B << PIN_B1);
        }
    }

    for (uint32_t Row = 0; Row < HALF; ++Row) {
        Addresses[Row] = (uint16_t)((Row & 1) << PIN_A | (Row >> 1 & 1) << PIN_B | (Row >> 2 & 1) << PIN_C |
                                    (Row >> 3 & 1) << PIN_D | (Row >> 4 & 1) << PIN_E);
    }
}

#define RCC_AHB2ENR 0x44020C8Cu
#define GPIOB_ODR   0x42020414u

static void
InitPins()
{
    #define GPIOB_MODER         0x42020400u
    #define GPIOB_OSPEEDR       0x42020408u
    #define RCC_AHB2ENR_GPIOBEN (1u << 1)
    REG32(RCC_AHB2ENR) |= RCC_AHB2ENR_GPIOBEN;
    REG32(GPIOB_ODR)     = 1u << PIN_OE;
    REG32(GPIOB_OSPEEDR) = 0xFFFFFFFF;
    REG32(GPIOB_MODER)   = 0x55555555;
}

static void
InitDma()
{
    #define RCC_AHB1ENR          0x44020C88u
    #define NVIC_ISER0           0xE000E100u
    #define GPDMA1_C0LBAR        0x40020050u
    #define GPDMA1_C0CR          0x40020064u
    #define GPDMA1_C0TR1         0x40020090u
    #define GPDMA1_C0TR2         0x40020094u
    #define GPDMA1_C0DAR         0x400200A0u
    #define GPDMA1_C0LLR         0x400200CCu
    #define IRQ_GPDMA1_CH0       27
    #define RCC_AHB1ENR_GPDMA1EN (1u << 0)
    #define DMA_CCR_EN           (1u << 0)
    #define DMA_CCR_RESET        (1u << 1)
    #define DMA_CCR_TCIE         (1u << 8)
    #define DMA_CFCR_ALL         (0x7Fu << 8)
    #define DMA_CTR1_SDW_16      (1u << 0)
    #define DMA_CTR1_SINC        (1u << 3)
    #define DMA_CTR1_DDW_16      (1u << 16)
    #define DMA_CTR2_REQSEL_TIM6 4
    #define DMA_CTR2_DREQ        (1u << 10)
    #define DMA_CLLR_ULL         (1u << 16)
    #define DMA_CLLR_USA         (1u << 28)
    #define DMA_CLLR_UB1         (1u << 29)
    REG32(RCC_AHB1ENR) |= RCC_AHB1ENR_GPDMA1EN;
    CortexmVectors[16 + IRQ_GPDMA1_CH0] = (uint32_t)DmaHandler;
    REG32(NVIC_ISER0) = 1u << IRQ_GPDMA1_CH0;

    uint32_t LliAddress = (uint32_t)&DmaLli;
    DmaLli.Br1 = SAMPLES * 2;
    DmaLli.Sar = (uint32_t)Streams[0];
    DmaLli.Llr = (LliAddress & 0xFFFF) | DMA_CLLR_UB1 | DMA_CLLR_USA | DMA_CLLR_ULL;

    REG32(GPDMA1_C0CR)   = DMA_CCR_RESET;
    REG32(GPDMA1_C0TR1)  = DMA_CTR1_SDW_16 | DMA_CTR1_SINC | DMA_CTR1_DDW_16;
    REG32(GPDMA1_C0TR2)  = DMA_CTR2_REQSEL_TIM6 | DMA_CTR2_DREQ;
    REG32(GPDMA1_C0DAR)  = GPIOB_ODR;
    REG32(GPDMA1_C0LBAR) = LliAddress & 0xFFFF0000;
    REG32(GPDMA1_C0LLR)  = DmaLli.Llr;
    REG32(GPDMA1_C0FCR)  = DMA_CFCR_ALL;
    REG32(GPDMA1_C0CR)   = DMA_CCR_TCIE | DMA_CCR_EN;
}

static void
InitTimer()
{
    #define RCC_APB1LENR        0x44020C9Cu
    #define TIM6_CR1            0x40001000u
    #define TIM6_DIER           0x4000100Cu
    #define TIM6_ARR            0x4000102Cu
    #define RCC_APB1LENR_TIM6EN (1u << 4)
    #define TIM_CR1_CEN         (1u << 0)
    #define TIM_DIER_UDE        (1u << 8)
    REG32(RCC_APB1LENR) |= RCC_APB1LENR_TIM6EN;
    REG32(TIM6_ARR)  = 32000000 / (SAMPLES * 50) - 1;
    REG32(TIM6_DIER) = TIM_DIER_UDE;
    REG32(TIM6_CR1)  = TIM_CR1_CEN;
}

static void
InitRng()
{
    #define RCC_CR            0x44020C00u
    #define RNG_CR            0x420C0800u
    #define RCC_CR_HSI48ON    (1u << 12)
    #define RCC_CR_HSI48RDY   (1u << 13)
    #define RCC_AHB2ENR_RNGEN (1u << 18)
    #define RNG_CR_RNGEN      (1u << 2)
    REG32(RCC_CR) |= RCC_CR_HSI48ON;
    while (!(REG32(RCC_CR) & RCC_CR_HSI48RDY)) {
    }

    REG32(RCC_AHB2ENR) |= RCC_AHB2ENR_RNGEN;
    REG32(RNG_CR) = RNG_CR_RNGEN;
}

static uint32_t
ReadRng()
{
    #define RNG_SR      0x420C0804u
    #define RNG_DR      0x420C0808u
    #define RNG_SR_DRDY (1u << 0)
    #define RNG_SR_CECS (1u << 1)
    #define RNG_SR_SECS (1u << 2)
    for (;;) {
        uint32_t Status = REG32(RNG_SR);
        if (Status & (RNG_SR_CECS | RNG_SR_SECS))
            return 0;

        if (Status & RNG_SR_DRDY)
            return REG32(RNG_DR);
    }
}

static uint32_t
Random()
{
    RandomState ^= RandomState << 13;
    RandomState ^= RandomState >> 17;
    RandomState ^= RandomState << 5;
    return RandomState;
}

static uint32_t
CountBits(uint32_t Value)
{
    Value = Value - (Value >> 1 & 0x55555555u);
    Value = (Value & 0x33333333u) + (Value >> 2 & 0x33333333u);
    Value = (Value + (Value >> 4)) & 0x0F0F0F0Fu;
    return Value * 0x01010101u >> 24;
}

static bool
GetCell(uint32_t* Plane, int32_t X, int32_t Y)
{
    return Plane[Y * WORDS + X / 32] >> (X % 32) & 1;
}

static void
SetCell(uint32_t* Plane, int32_t X, int32_t Y)
{
    Plane[Y * WORDS + X / 32] |= 1u << (X % 32);
}

static uint32_t
West(uint32_t* Row, uint32_t W)
{
    return Row[W] << 1 | Row[W - 1] >> 31;
}

static uint32_t
East(uint32_t* Row, uint32_t W)
{
    return Row[W] >> 1 | Row[W + 1] << 31;
}

static void
AddNeighbour(uint32_t Neighbour, uint32_t* Ones, uint32_t* Twos, uint32_t* Many)
{
    uint32_t CarryOne = *Ones & Neighbour;
    *Ones ^= Neighbour;
    uint32_t CarryTwo = *Twos & CarryOne;
    *Twos ^= CarryOne;
    *Many |= CarryTwo;
}

static void
ClearAroundView(uint32_t* Plane)
{
    int32_t Top = ViewY - MARGIN;
    int32_t Bottom = ViewY + HEIGHT + MARGIN;
    int32_t Left = (ViewX - MARGIN) / 32;
    int32_t Right = (ViewX + WIDTH + MARGIN) / 32;

    for (int32_t y = 0; y < FIELD; ++y) {
        for (int32_t w = 0; w < WORDS; ++w) {
            bool Kept = y >= Top && y < Bottom && w >= Left && w <= Right;
            if (!Kept)
                Plane[y * WORDS + w] = 0;
        }
    }
}

static void
Seed(uint32_t* Plane)
{
    #define SOUP 128
    ClearAroundView(Planes[0]);
    ClearAroundView(Planes[1]);
    RandomState ^= ReadRng();

    int32_t SoupX = 0;
    int32_t SoupY = 0;
    for (;;) {
        SoupX = MARGIN + (int32_t)(Random() % (FIELD - 2 * MARGIN - SOUP));
        SoupY = MARGIN + (int32_t)(Random() % (FIELD - 2 * MARGIN - SOUP));
        bool Apart = SoupX >= ViewX + WIDTH + MARGIN || SoupX + SOUP <= ViewX - MARGIN ||
                     SoupY >= ViewY + HEIGHT + MARGIN || SoupY + SOUP <= ViewY - MARGIN;
        if (Apart)
            break;
    }

    for (int32_t y = 0; y < SOUP; ++y) {
        for (int32_t x = 0; x < SOUP; ++x) {
            if (Random() % 3 == 0)
                SetCell(Plane, SoupX + x, SoupY + y);
        }
    }

    TargetX    = SoupX + (SOUP - WIDTH) / 2;
    TargetY    = SoupY + (SOUP - HEIGHT) / 2;
    Generation = 0;
    Quiet      = 0;
    Watched    = 0;
    Dead       = 0;
}

static void
Step(uint32_t* From, uint32_t* To)
{
    memset(Blocks, 0, sizeof(Blocks));

    for (uint32_t y = 1; y < FIELD - 1; ++y) {
        uint32_t* Up = From + (y - 1) * WORDS;
        uint32_t* Row = From + y * WORDS;
        uint32_t* Down = From + (y + 1) * WORDS;
        uint32_t* Out = To + y * WORDS;

        for (uint32_t w = 1; w < WORDS - 1; ++w) {
            uint32_t Ones = 0;
            uint32_t Twos = 0;
            uint32_t Many = 0;
            AddNeighbour(West(Up, w), &Ones, &Twos, &Many);
            AddNeighbour(Up[w], &Ones, &Twos, &Many);
            AddNeighbour(East(Up, w), &Ones, &Twos, &Many);
            AddNeighbour(West(Row, w), &Ones, &Twos, &Many);
            AddNeighbour(East(Row, w), &Ones, &Twos, &Many);
            AddNeighbour(West(Down, w), &Ones, &Twos, &Many);
            AddNeighbour(Down[w], &Ones, &Twos, &Many);
            AddNeighbour(East(Down, w), &Ones, &Twos, &Many);

            uint32_t Next = Twos & ~Many & (Ones | Row[w]);
            uint32_t TwoBack = Out[w];
            Out[w] = Next;

            uint32_t Changed = Next ^ TwoBack;
            if (Changed) {
                uint32_t* Halves = Blocks[y / BLOCK] + w * 2;
                Halves[0] += CountBits(Changed & 0xFFFF);
                Halves[1] += CountBits(Changed >> 16);
            }
        }
    }
}

static uint32_t
Activity(int32_t X, int32_t Y)
{
    uint32_t Sum = 0;
    for (int32_t by = Y / BLOCK; by <= (Y + HEIGHT - 1) / BLOCK; ++by) {
        for (int32_t bx = X / BLOCK; bx <= (X + WIDTH - 1) / BLOCK; ++bx)
            Sum += Blocks[by][bx];
    }

    return Sum;
}

static void
Frame(int32_t X, int32_t Y)
{
    uint32_t Sum = 0;
    uint32_t SumX = 0;
    uint32_t SumY = 0;

    for (int32_t by = Y / BLOCK; by <= (Y + HEIGHT - 1) / BLOCK; ++by) {
        for (int32_t bx = X / BLOCK; bx <= (X + WIDTH - 1) / BLOCK; ++bx) {
            uint32_t Here = Blocks[by][bx];
            Sum  += Here;
            SumX += Here * (uint32_t)(bx * BLOCK + BLOCK / 2);
            SumY += Here * (uint32_t)(by * BLOCK + BLOCK / 2);
        }
    }

    TargetX = ClampI32((int32_t)(SumX / Sum) - WIDTH / 2, 0, FIELD - WIDTH);
    TargetY = ClampI32((int32_t)(SumY / Sum) - HEIGHT / 2, 0, FIELD - HEIGHT);
    Quiet   = 0;
    Watched = 0;
}

static void
Watch()
{
    #define LIVELY 60
    #define QUIET  20
    #define BORED  150
    uint32_t Best = 0;
    int32_t BestX = 0;
    int32_t BestY = 0;
    uint32_t Other = 0;
    int32_t OtherX = 0;
    int32_t OtherY = 0;

    for (int32_t y = 0; y <= FIELD - HEIGHT; y += BLOCK) {
        for (int32_t x = 0; x <= FIELD - WIDTH; x += BLOCK) {
            uint32_t Here = Activity(x, y);
            if (Here > Best) {
                Best  = Here;
                BestX = x;
                BestY = y;
            }

            bool Elsewhere = AbsI32(x - TargetX) >= WIDTH || AbsI32(y - TargetY) >= HEIGHT;
            if (Elsewhere && Here > Other) {
                Other  = Here;
                OtherX = x;
                OtherY = y;
            }
        }
    }

    if (Best < LIVELY) {
        ++Dead;
        return;
    }

    Dead = 0;
    ++Watched;

    if (Activity(TargetX, TargetY) < LIVELY)
        ++Quiet;
    else
        Quiet = 0;

    if (Quiet >= QUIET) {
        Frame(BestX, BestY);
        return;
    }

    if (Watched >= BORED && Other >= LIVELY)
        Frame(OtherX, OtherY);
}

static int32_t
Accelerate(int32_t Velocity, int32_t Distance)
{
    #define PAN  4
    #define EASE 8
    int32_t Wanted = ClampI32(Distance / EASE, -PAN, PAN);
    if (Wanted == 0 && Distance != 0)
        Wanted = Distance > 0 ? 1 : -1;

    return Velocity + ClampI32(Wanted - Velocity, -1, 1);
}

static void
MoveView()
{
    VelocityX = Accelerate(VelocityX, TargetX - ViewX);
    VelocityY = Accelerate(VelocityY, TargetY - ViewY);
    ViewX     = ClampI32(ViewX + VelocityX, 0, FIELD - WIDTH);
    ViewY     = ClampI32(ViewY + VelocityY, 0, FIELD - HEIGHT);
}

static void
UpdateAges(uint32_t* Plane, uint8_t* Old, uint8_t* New, int32_t MoveX, int32_t MoveY)
{
    for (int32_t y = 0; y < HEIGHT; ++y) {
        for (int32_t x = 0; x < WIDTH; ++x) {
            uint8_t Age = 0;

            if (GetCell(Plane, ViewX + x, ViewY + y)) {
                int32_t OldX = x + MoveX;
                int32_t OldY = y + MoveY;
                int32_t Before = AGES - 1;
                if (OldX >= 0 && OldX < WIDTH && OldY >= 0 && OldY < HEIGHT)
                    Before = Old[OldY * WIDTH + OldX];

                Age = (uint8_t)MinI32(Before + 1, AGES - 1);
            }

            New[y * WIDTH + x] = Age;
        }
    }
}

static void
BuildStream(uint8_t* Cells, uint16_t* Stream)
{
    #define BRIGHTNESS 2
    #define LIT        (WIDTH * BRIGHTNESS / 100)
    uint16_t Address = Addresses[HALF - 1];
    uint32_t At = 0;

    for (uint32_t Pass = 0; Pass < PASSES; ++Pass) {
        for (uint32_t Row = 0; Row < HALF; ++Row) {
            uint8_t* Top = Cells + Row * WIDTH;
            uint8_t* Bottom = Top + HALF * WIDTH;
            uint16_t Off = 0;

            for (uint32_t x = 0; x < WIDTH; ++x) {
                if (x == LIT) {
                    Address = Addresses[Row];
                    Off = 1u << PIN_OE;
                }

                uint16_t Pins = Address | Off | Upper[Top[x]][Pass] | Lower[Bottom[x]][Pass];
                Stream[At++] = Pins;
                Stream[At++] = Pins | 1u << PIN_CLK;
            }

            Stream[At++] = Address | Off | 1u << PIN_LAT;
            Stream[At++] = Address | Off;
        }
    }
}

static void
UserMain()
{
    #define DEAD  100
    #define LIMIT 12000
    InitFlash();
    InitTables();
    InitPins();
    InitDma();
    InitTimer();
    InitRng();

    uint32_t Front = 0;
    uint32_t Swapped = 0;

    Seed(Planes[Front]);

    for (;;) {
        if (Dead >= DEAD || Generation >= LIMIT)
            Seed(Planes[Front]);

        uint32_t* Next = Planes[Front ^ 1];
        Step(Planes[Front], Next);
        Watch();

        int32_t LastX = ViewX;
        int32_t LastY = ViewY;
        MoveView();
        UpdateAges(Next, Ages[Front], Ages[Front ^ 1], ViewX - LastX, ViewY - LastY);
        ++Generation;

        while (Refreshes - Swapped < 2)
            asm volatile("wfi");

        BuildStream(Ages[Front ^ 1], Streams[Front ^ 1]);

        while (Refreshes - Swapped < 5)
            asm volatile("wfi");

        asm volatile("dmb" ::: "memory");
        DmaLli.Sar = (uint32_t)Streams[Front ^ 1];
        Swapped = Refreshes;
        Front ^= 1;
    }
}

#include "commons/includer.cc"
