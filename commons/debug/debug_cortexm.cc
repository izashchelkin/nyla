static uint32_t
DebugSemihost(uint32_t Operation, uint32_t Argument)
{
    uint32_t Result = 0;
    asm volatile("mov r0, %1\n"
                 "mov r1, %2\n"
                 "bkpt 0xab\n"
                 "mov %0, r0"
                 : "=r"(Result)
                 : "r"(Operation), "r"(Argument)
                 : "r0", "r1", "memory");

    return Result;
}

static void
DebugWrite(const char* Text)
{
    DebugSemihost(0x04, (uint32_t)Text);
}

[[noreturn]] static void
DebugExit(uint32_t Code)
{
    uint32_t Block[2] = {0x20026, Code};
    DebugSemihost(0x20, (uint32_t)Block);

    while (true) {
    }
}
