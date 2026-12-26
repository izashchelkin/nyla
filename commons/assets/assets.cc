#define ASSET_PATH_CAPACITY 1024
#define ASSET_IO_CHUNK ((uint64_t)1 << 30)

static char AssetRoot[ASSET_PATH_CAPACITY];

static void
AssetSetRoot(const char* Root)
{
    int Size = snprintf(AssetRoot, ASSET_PATH_CAPACITY, "%s", Root);
    DASSERT(Size >= 0 && Size < ASSET_PATH_CAPACITY, "asset root too long");
}

static bool
AssetPathIsAbsolute(const char* Path)
{
    return Path[0] == '/' || Path[0] == '\\' || (Path[0] && Path[1] == ':');
}
