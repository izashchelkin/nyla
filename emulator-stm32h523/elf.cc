struct elf32_header
{
    uint8_t  Ident[16];
    uint16_t Type;
    uint16_t Machine;
    uint32_t Version;
    uint32_t Entry;
    uint32_t ProgramOffset;
    uint32_t SectionOffset;
    uint32_t Flags;
    uint16_t HeaderSize;
    uint16_t ProgramSize;
    uint16_t ProgramCount;
    uint16_t SectionSize;
    uint16_t SectionCount;
    uint16_t SectionNames;
};

struct elf32_program
{
    uint32_t Type;
    uint32_t Offset;
    uint32_t Virtual;
    uint32_t Physical;
    uint32_t FileSize;
    uint32_t MemorySize;
    uint32_t Flags;
    uint32_t Align;
};

struct elf32_section
{
    uint32_t Name;
    uint32_t Type;
    uint32_t Flags;
    uint32_t Address;
    uint32_t Offset;
    uint32_t Size;
    uint32_t Link;
    uint32_t Info;
    uint32_t Align;
    uint32_t EntrySize;
};

struct elf32_symbol
{
    uint32_t Name;
    uint32_t Value;
    uint32_t Size;
    uint8_t  Info;
    uint8_t  Other;
    uint16_t Section;
};

#define ELF_PT_LOAD    1
#define ELF_SHT_SYMTAB 2
#define ELF_EM_ARM     40

static bool
ElfLoad(byteview Bytes)
{
    elf32_header* Header = (elf32_header*)Bytes.Data;
    if (Bytes.Size < sizeof(elf32_header) || memcmp(Header->Ident, "\x7f" "ELF\x01\x01", 6)) {
        LOG("elf: not a little endian elf32 file");
        return false;
    }

    if (Header->Machine != ELF_EM_ARM || Header->ProgramSize != sizeof(elf32_program)) {
        LOG("elf: not an arm executable");
        return false;
    }

    if ((uint64_t)Header->ProgramOffset + (uint64_t)Header->ProgramCount * sizeof(elf32_program) > Bytes.Size) {
        LOG("elf: program headers out of bounds");
        return false;
    }

    for (uint32_t i = 0; i < Header->ProgramCount; ++i) {
        elf32_program* Program = (elf32_program*)(Bytes.Data + Header->ProgramOffset) + i;
        if (Program->Type != ELF_PT_LOAD || !Program->MemorySize)
            continue;

        if (Program->FileSize > Program->MemorySize || (uint64_t)Program->Offset + Program->FileSize > Bytes.Size) {
            LOG("elf: segment %u out of bounds", i);
            return false;
        }

        uint8_t* Memory = Stm32Memory(Program->Physical, Program->MemorySize);
        if (!Memory) {
            LOG("elf: segment %u at %08x size %u is outside flash and sram", i, Program->Physical, Program->MemorySize);
            return false;
        }

        memcpy(Memory, Bytes.Data + Program->Offset, Program->FileSize);
        memset(Memory + Program->FileSize, 0, Program->MemorySize - Program->FileSize);
    }

    return true;
}

static bool
ElfSymbol(byteview Bytes, const char* Name, uint32_t* Value)
{
    elf32_header* Header = (elf32_header*)Bytes.Data;
    if (Header->SectionSize != sizeof(elf32_section))
        return false;

    if ((uint64_t)Header->SectionOffset + (uint64_t)Header->SectionCount * sizeof(elf32_section) > Bytes.Size)
        return false;

    elf32_section* Sections = (elf32_section*)(Bytes.Data + Header->SectionOffset);
    uint64_t Length = strlen(Name) + 1;

    for (uint32_t i = 0; i < Header->SectionCount; ++i) {
        elf32_section* Symbols = Sections + i;
        if (Symbols->Type != ELF_SHT_SYMTAB || Symbols->Link >= Header->SectionCount)
            continue;

        elf32_section* Strings = Sections + Symbols->Link;
        if ((uint64_t)Symbols->Offset + Symbols->Size > Bytes.Size || (uint64_t)Strings->Offset + Strings->Size > Bytes.Size)
            return false;

        for (uint32_t j = 0; j < Symbols->Size / sizeof(elf32_symbol); ++j) {
            elf32_symbol* Symbol = (elf32_symbol*)(Bytes.Data + Symbols->Offset) + j;
            if ((uint64_t)Symbol->Name + Length > Strings->Size)
                continue;

            if (memcmp(Bytes.Data + Strings->Offset + Symbol->Name, Name, Length))
                continue;

            *Value = Symbol->Value;
            return true;
        }
    }

    return false;
}
