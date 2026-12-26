#define SAVE_PATH_CAPACITY 1024
#define SAVE_FILE_NAME_CAPACITY 32
#define SAVE_IO_CHUNK ((uint64_t)1 << 30)

struct save_desc
{
    const char* Name;
    uint32_t    SlotCount;
    uint64_t    SlotSize;
    uint64_t    SharedSize;
};

struct save_state
{
    char     Directory[SAVE_PATH_CAPACITY];
    uint32_t SlotCount;
    uint64_t SlotSize;
    uint64_t SharedSize;
    uint32_t Slot;
    bool     Selected;
};

static save_state Saves;
