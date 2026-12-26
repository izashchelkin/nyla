extern "C" uint32_t __data_start[];
extern "C" uint32_t __data_end[];
extern "C" uint32_t __data_load[];
extern "C" uint32_t __bss_start[];
extern "C" uint32_t __bss_end[];
extern "C" uint32_t __stack_top[];

extern "C" void
CortexmStart()
{
    REG32(0xE000ED88) |= 0xFu << 20;
    asm volatile("dsb\n"
                 "isb" ::: "memory");

    for (uint32_t* At = __data_start; At < __data_end; ++At)
        *At = __data_load[At - __data_start];

    for (uint32_t* At = __bss_start; At < __bss_end; ++At)
        *At = 0;

    CortexmVectors[0] = (uint32_t)__stack_top;
    for (uint32_t I = 1; I < DEVICE_VECTORS; ++I)
        CortexmVectors[I] = (uint32_t)CortexmUnexpected;

    REG32(0xE000ED08) = (uint32_t)CortexmVectors;
    asm volatile("dsb\n"
                 "isb" ::: "memory");

    UserMain();

    while (true)
        asm volatile("wfi");
}

__attribute__((section(".vectors"), used)) static void (*CortexmBoot[16])() = {
    (void (*)())__stack_top, CortexmStart,      CortexmUnexpected, CortexmUnexpected,
    CortexmUnexpected,       CortexmUnexpected, CortexmUnexpected, CortexmUnexpected,
    CortexmUnexpected,       CortexmUnexpected, CortexmUnexpected, CortexmUnexpected,
    CortexmUnexpected,       CortexmUnexpected, CortexmUnexpected, CortexmUnexpected,
};
