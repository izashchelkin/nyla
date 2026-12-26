struct wav_fmt
{
    uint16_t FormatTag;
    uint16_t NumChannels;
    uint32_t NumSamplesPerSec;
    uint32_t NumAvgBytesPerSec;
    uint16_t NumBlockAlign;
    uint16_t BitsPerSample;
};

struct parse_wav_result
{
    wav_fmt  Fmt;
    byteview Data;
    bool     Ok;
};

static parse_wav_result
ParseWavFile(byteview Bytes)
{
    parse_wav_result Result{};

    if (Bytes.Size < 12)
        return Result;

    if (memcmp(Bytes.Data, "RIFF", 4) != 0 || memcmp(Bytes.Data + 8, "WAVE", 4) != 0)
        return Result;

    static uint8_t PcmSubFormat[16] = {
        0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71,
    };

    bool HaveFmt = false;

    uint64_t Offset = 12;

    while (Offset + 8 <= Bytes.Size) {
        uint8_t* Chunk = Bytes.Data + Offset;

        uint32_t ChunkSize = *(uint32_t*)(Chunk + 4);

        uint8_t* Body = Bytes.Data + Offset + 8;

        if (Offset + 8ull + ChunkSize > Bytes.Size)
            ChunkSize = (uint32_t)(Bytes.Size - Offset - 8);

        if (memcmp(Chunk, "fmt ", 4) == 0 && ChunkSize >= 16) {
            memset(&Result.Fmt, 0, sizeof(Result.Fmt));
            Result.Fmt.FormatTag         = *(uint16_t*)(Body + 0);
            Result.Fmt.NumChannels       = *(uint16_t*)(Body + 2);
            Result.Fmt.NumSamplesPerSec  = *(uint32_t*)(Body + 4);
            Result.Fmt.NumAvgBytesPerSec = *(uint32_t*)(Body + 8);
            Result.Fmt.NumBlockAlign     = *(uint16_t*)(Body + 12);
            Result.Fmt.BitsPerSample     = *(uint16_t*)(Body + 14);

            if (Result.Fmt.FormatTag == 0xFFFE && ChunkSize >= 40) {
                if (memcmp(Body + 24, PcmSubFormat, sizeof(PcmSubFormat)) != 0)
                    return Result;

                Result.Fmt.FormatTag = 1;
            }

            HaveFmt = true;
        } else if (memcmp(Chunk, "data", 4) == 0) {
            Result.Data = byteview{Body, ChunkSize};
        }

        Offset += 8 + ChunkSize + (ChunkSize & 1u);
    }

    if (!HaveFmt)
        return Result;

    if (Result.Fmt.FormatTag != 1 || Result.Fmt.BitsPerSample != 16)
        return Result;

    if (Result.Fmt.NumChannels == 0 || Result.Fmt.NumSamplesPerSec == 0)
        return Result;

    if (Result.Data.Size == 0)
        return Result;

    Result.Ok = true;

    return Result;
}
