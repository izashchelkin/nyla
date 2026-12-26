struct rhi_texture_heap_block
{
    rhi_heap Heap;
    uint64_t Size;
    uint32_t Placed;
};

struct rhi_texture_heap_placement
{
    rhi_texture Texture;
    uint32_t    Block;
    uint64_t    Offset;
    uint64_t    Size;
};

struct rhi_texture_heap
{
    const char*                 Name;
    rhi_heap_kind               Kind;
    uint64_t                    BlockSize;
    uint32_t                    MaxBlocks;
    uint32_t                    MaxPlacements;
    rhi_texture_heap_block*     Blocks;
    rhi_texture_heap_placement* Placements;
    uint32_t                    PlacementsCount;
    uint32_t                    BlocksCount;
    uint64_t                    Memory;
    uint64_t                    Used;
};

static void
RhiTextureHeapInit(rhi_texture_heap* Heap, alloc* Alloc, const char* Name, rhi_heap_kind Kind, uint64_t BlockSize,
                   uint32_t MaxBlocks, uint32_t MaxPlacements)
{
    DASSERT(BlockSize && BlockSize % RHI_HEAP_ALIGNMENT == 0, "block size must be a multiple of RHI_HEAP_ALIGNMENT");
    DASSERT(MaxBlocks && MaxPlacements);

    *Heap = rhi_texture_heap{};
    Heap->Name = Name;
    Heap->Kind = Kind;
    Heap->BlockSize = BlockSize;
    Heap->MaxBlocks = MaxBlocks;
    Heap->MaxPlacements = MaxPlacements;
    Heap->Blocks = PUSH_ALLOC(Alloc, rhi_texture_heap_block, MaxBlocks);
    Heap->Placements = PUSH_ALLOC(Alloc, rhi_texture_heap_placement, MaxPlacements);
    memset(Heap->Blocks, 0, MaxBlocks * sizeof(rhi_texture_heap_block));
}

static void
RhiTextureHeapConsiderGap(uint64_t Begin, uint64_t End, rhi_allocation_info Info, uint32_t Block, uint64_t* Best,
                          uint32_t* BestBlock, uint64_t* BestOffset)
{
    uint64_t Start = ALIGN_UP(Begin, Info.Alignment);
    if (Start > End || End - Start < Info.Size || End - Begin >= *Best)
        return;

    *Best = End - Begin;
    *BestBlock = Block;
    *BestOffset = Start;
}

static bool
RhiTextureHeapFindGap(rhi_texture_heap* Heap, rhi_allocation_info Info, uint32_t* Block, uint64_t* Offset)
{
    uint64_t Best = UINT64_MAX;
    uint32_t Index = 0;

    for (uint32_t i = 0; i < Heap->MaxBlocks; ++i) {
        rhi_texture_heap_block* Candidate = &Heap->Blocks[i];
        if (!Candidate->Heap)
            continue;

        uint64_t Cursor = 0;
        for (; Index < Heap->PlacementsCount && Heap->Placements[Index].Block == i; ++Index) {
            rhi_texture_heap_placement* Placement = &Heap->Placements[Index];
            RhiTextureHeapConsiderGap(Cursor, Placement->Offset, Info, i, &Best, Block, Offset);
            Cursor = Placement->Offset + Placement->Size;
        }

        RhiTextureHeapConsiderGap(Cursor, Candidate->Size, Info, i, &Best, Block, Offset);
    }

    return Best != UINT64_MAX;
}

static bool
RhiTextureHeapGrow(rhi_texture_heap* Heap, rhi_allocation_info Info, uint32_t* Index)
{
    uint64_t Size = MAX(Heap->BlockSize, ALIGN_UP(Info.Size, (uint64_t)RHI_HEAP_ALIGNMENT));

    for (uint32_t i = 0; i < Heap->MaxBlocks; ++i) {
        rhi_texture_heap_block* Block = &Heap->Blocks[i];
        if (Block->Heap)
            continue;

        Block->Heap = RhiCreateHeap(Heap->Name, Heap->Kind, Size);
        Block->Size = Size;
        Block->Placed = 0;
        ++Heap->BlocksCount;
        Heap->Memory += Size;
        *Index = i;

        return true;
    }

    return false;
}

static rhi_texture
RhiTextureHeapCreate(rhi_texture_heap* Heap, const char* Name, uint32_t Width, uint32_t Height, uint32_t MipLevels,
                     rhi_texture_usage Usage, rhi_texture_format Format)
{
    if (Heap->PlacementsCount == Heap->MaxPlacements)
        return nullptr;

    rhi_allocation_info Info = RhiGetTextureAllocationInfo(Width, Height, MipLevels, Usage, Format);

    uint32_t Block = 0;
    uint64_t Offset = 0;
    if (!RhiTextureHeapFindGap(Heap, Info, &Block, &Offset) && !RhiTextureHeapGrow(Heap, Info, &Block))
        return nullptr;

    rhi_texture_heap_block* Target = &Heap->Blocks[Block];
    rhi_texture Texture = RhiCreatePlacedTexture(Name, Target->Heap, Offset, Width, Height, MipLevels, Usage, Format);
    ++Target->Placed;
    Heap->Used += Info.Size;

    uint32_t Index = 0;
    for (; Index < Heap->PlacementsCount; ++Index) {
        rhi_texture_heap_placement* Placement = &Heap->Placements[Index];
        if (Placement->Block > Block || (Placement->Block == Block && Placement->Offset > Offset))
            break;
    }

    memmove(&Heap->Placements[Index + 1], &Heap->Placements[Index],
            (Heap->PlacementsCount - Index) * sizeof(rhi_texture_heap_placement));
    Heap->Placements[Index] = rhi_texture_heap_placement{Texture, Block, Offset, Info.Size};
    ++Heap->PlacementsCount;

    return Texture;
}

static bool
RhiTextureHeapHasSpare(rhi_texture_heap* Heap, uint32_t Except)
{
    for (uint32_t i = 0; i < Heap->MaxBlocks; ++i) {
        rhi_texture_heap_block* Block = &Heap->Blocks[i];
        if (i != Except && Block->Heap && !Block->Placed && Block->Size == Heap->BlockSize)
            return true;
    }

    return false;
}

static void
RhiTextureHeapDestroy(rhi_texture_heap* Heap, rhi_texture Texture)
{
    uint32_t Index = 0;
    while (Index < Heap->PlacementsCount && Heap->Placements[Index].Texture != Texture)
        ++Index;

    DASSERT(Index < Heap->PlacementsCount, "texture is not in the heap");

    uint32_t BlockIndex = Heap->Placements[Index].Block;
    rhi_texture_heap_block* Block = &Heap->Blocks[BlockIndex];
    Heap->Used -= Heap->Placements[Index].Size;

    RhiDestroyTexture(Texture);
    --Heap->PlacementsCount;
    memmove(&Heap->Placements[Index], &Heap->Placements[Index + 1],
            (Heap->PlacementsCount - Index) * sizeof(rhi_texture_heap_placement));

    --Block->Placed;
    if (Block->Placed || (Block->Size == Heap->BlockSize && !RhiTextureHeapHasSpare(Heap, BlockIndex)))
        return;

    RhiDestroyHeap(Block->Heap);
    --Heap->BlocksCount;
    Heap->Memory -= Block->Size;
    *Block = rhi_texture_heap_block{};
}
