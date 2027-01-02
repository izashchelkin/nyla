#define FILE_PATH_CAPACITY 4096
#define FILE_IO_CHUNK ((uint64_t)1 << 30)

#define PATH_MISSING 0
#define PATH_FILE 1
#define PATH_DIRECTORY 2
#define PATH_LINK 3
#define PATH_OTHER 4
