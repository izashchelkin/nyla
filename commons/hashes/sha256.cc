#define SHA256_DIGEST_SIZE 32
#define SHA256_HEX_SIZE 64
#define SHA256_BLOCK_SIZE 64
#define SHA256_ROTATE(Value, Count) (((Value) >> (Count)) | ((Value) << (32 - (Count))))

struct sha256
{
    uint32_t State[8];
    uint64_t Size;
    uint8_t  Block[SHA256_BLOCK_SIZE];
};

static uint32_t Sha256Rounds[64]{
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
    0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
    0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
    0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
    0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

static void
Sha256Init(sha256* Hash)
{
    *Hash = sha256{{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}};
}

#define SHA256_ROUND(A, B, C, D, E, F, G, H, i)                                                                                        \
    H += (SHA256_ROTATE(E, 6) ^ SHA256_ROTATE(E, 11) ^ SHA256_ROTATE(E, 25)) + (G ^ (E & (F ^ G))) + Sha256Rounds[i] + Words[(i) & 15]; \
    D += H;                                                                                                                            \
    H += (SHA256_ROTATE(A, 2) ^ SHA256_ROTATE(A, 13) ^ SHA256_ROTATE(A, 22)) + ((A & B) | (C & (A | B)))

static void
Sha256Block(sha256* Hash, uint8_t* Data)
{
    uint32_t Words[16];
    for (int i = 0; i < 16; ++i)
        Words[i] = ByteSwap32(((uint32_t*)Data)[i]);

    uint32_t A = Hash->State[0];
    uint32_t B = Hash->State[1];
    uint32_t C = Hash->State[2];
    uint32_t D = Hash->State[3];
    uint32_t E = Hash->State[4];
    uint32_t F = Hash->State[5];
    uint32_t G = Hash->State[6];
    uint32_t H = Hash->State[7];

    for (int i = 0; i < 64; i += 8) {
        if (i >= 16) {
            for (int j = i; j < i + 8; ++j) {
                uint32_t Early = Words[(j + 1) & 15];
                uint32_t Late = Words[(j + 14) & 15];
                uint32_t Low = SHA256_ROTATE(Early, 7) ^ SHA256_ROTATE(Early, 18) ^ (Early >> 3);
                uint32_t High = SHA256_ROTATE(Late, 17) ^ SHA256_ROTATE(Late, 19) ^ (Late >> 10);
                Words[j & 15] += Low + Words[(j + 9) & 15] + High;
            }
        }

        SHA256_ROUND(A, B, C, D, E, F, G, H, i);
        SHA256_ROUND(H, A, B, C, D, E, F, G, i + 1);
        SHA256_ROUND(G, H, A, B, C, D, E, F, i + 2);
        SHA256_ROUND(F, G, H, A, B, C, D, E, i + 3);
        SHA256_ROUND(E, F, G, H, A, B, C, D, i + 4);
        SHA256_ROUND(D, E, F, G, H, A, B, C, i + 5);
        SHA256_ROUND(C, D, E, F, G, H, A, B, i + 6);
        SHA256_ROUND(B, C, D, E, F, G, H, A, i + 7);
    }

    Hash->State[0] += A;
    Hash->State[1] += B;
    Hash->State[2] += C;
    Hash->State[3] += D;
    Hash->State[4] += E;
    Hash->State[5] += F;
    Hash->State[6] += G;
    Hash->State[7] += H;
}

static void
Sha256Update(sha256* Hash, uint8_t* Data, uint64_t Size)
{
    uint64_t Used = Hash->Size % SHA256_BLOCK_SIZE;
    Hash->Size += Size;
    if (Used) {
        uint64_t Fill = SHA256_BLOCK_SIZE - Used;
        if (Size < Fill) {
            memcpy(Hash->Block + Used, Data, Size);
            return;
        }

        memcpy(Hash->Block + Used, Data, Fill);
        Sha256Block(Hash, Hash->Block);
        Data += Fill;
        Size -= Fill;
    }

    for (; Size >= SHA256_BLOCK_SIZE; Size -= SHA256_BLOCK_SIZE, Data += SHA256_BLOCK_SIZE)
        Sha256Block(Hash, Data);

    memcpy(Hash->Block, Data, Size);
}

static void
Sha256Final(sha256* Hash, uint8_t* Digest)
{
    uint64_t Bits = Hash->Size * 8;
    uint8_t Padding[SHA256_BLOCK_SIZE + 8]{0x80};
    uint64_t Used = Hash->Size % SHA256_BLOCK_SIZE;
    uint64_t Fill = Used < 56 ? 56 - Used : 120 - Used;
    for (int i = 0; i < 8; ++i)
        Padding[Fill + i] = (uint8_t)(Bits >> (56 - 8 * i));

    Sha256Update(Hash, Padding, Fill + 8);

    for (int i = 0; i < 8; ++i) {
        for (int Byte = 0; Byte < 4; ++Byte)
            Digest[4 * i + Byte] = (uint8_t)(Hash->State[i] >> (24 - 8 * Byte));
    }
}

static void
Sha256Hex(uint8_t* Digest, char* Hex)
{
    char Digits[] = "0123456789abcdef";
    for (int i = 0; i < SHA256_DIGEST_SIZE; ++i) {
        Hex[2 * i] = Digits[Digest[i] >> 4];
        Hex[2 * i + 1] = Digits[Digest[i] & 15];
    }
}

static void
Sha256View(byteview Data, char* Hex)
{
    sha256 Hash{};
    Sha256Init(&Hash);
    Sha256Update(&Hash, Data.Data, Data.Size);
    uint8_t Digest[SHA256_DIGEST_SIZE];
    Sha256Final(&Hash, Digest);
    Sha256Hex(Digest, Hex);
}
