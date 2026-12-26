#define TABLE_MAGIC 0x4254594eu
#define TABLE_VERSION 2
#define TABLE_COLUMN_CAPACITY 1024
#define TABLE_ROW_CAPACITY_MIN 64

struct table_header
{
    uint32_t Magic;
    uint32_t Version;
    uint32_t ColumnCount;
    uint32_t KeyCount;
    uint64_t RowCount;
    uint64_t HeapSize;
};

struct table_cell
{
    uint32_t Offset;
    uint32_t Size;
};

struct table
{
    uint32_t    ColumnCount;
    uint32_t    KeyCount;
    uint64_t    RowCount;
    uint64_t    SortedCount;
    uint64_t    RowCapacity;
    byteview*   Cells;
    uint8_t*    Deleted;
    table_cell* FileCells;
    uint8_t*    FileHeap;
};

static bool
TableFits(alloc* Alloc, uint64_t Size, uint64_t Count)
{
    uint64_t Available = (uint64_t)(Alloc->End - ALIGN_UP(Alloc->At, alignof(uint64_t)));

    return !Count || Size <= Available / Count;
}

static void
TableInit(table* Table, uint32_t ColumnCount, uint32_t KeyCount)
{
    DASSERT(KeyCount && KeyCount <= ColumnCount && ColumnCount <= TABLE_COLUMN_CAPACITY);

    *Table = table{};
    Table->ColumnCount = ColumnCount;
    Table->KeyCount = KeyCount;
}

static byteview
TableValue(table* Table, uint64_t Row, uint32_t Column)
{
    uint64_t i = Row * Table->ColumnCount + Column;
    if (Table->Cells)
        return Table->Cells[i];

    table_cell* Cell = Table->FileCells + i;

    return byteview{Table->FileHeap + Cell->Offset, Cell->Size};
}

static bool
TableLoad(table* Table, uint8_t* Data, uint64_t Size)
{
    if (Size < sizeof(table_header) || (uintptr_t)Data % alignof(table_header))
        return false;

    table_header* Header = (table_header*)Data;
    if (Header->Magic != TABLE_MAGIC || Header->Version != TABLE_VERSION || !Header->KeyCount ||
        Header->KeyCount > Header->ColumnCount || Header->ColumnCount > TABLE_COLUMN_CAPACITY)
        return false;

    uint64_t RowSize = (uint64_t)Header->ColumnCount * sizeof(table_cell);
    if (Header->RowCount > (Size - sizeof(table_header)) / RowSize)
        return false;

    uint64_t CellCount = Header->RowCount * Header->ColumnCount;
    table_cell* Cells = (table_cell*)(Header + 1);
    if (Size - sizeof(table_header) - CellCount * sizeof(table_cell) != Header->HeapSize)
        return false;

    for (uint64_t i = 0; i < CellCount; ++i) {
        if (Cells[i].Offset > Header->HeapSize || Cells[i].Size > Header->HeapSize - Cells[i].Offset)
            return false;
    }

    TableInit(Table, Header->ColumnCount, Header->KeyCount);
    Table->RowCount = Header->RowCount;
    Table->SortedCount = Header->RowCount;
    Table->FileCells = Cells;
    Table->FileHeap = (uint8_t*)(Cells + CellCount);

    for (uint64_t Row = 1; Row < Table->RowCount; ++Row) {
        int Diff = 0;

        for (uint32_t i = 0; i < Table->KeyCount && !Diff; ++i) {
            byteview Previous = TableValue(Table, Row - 1, i);
            byteview Current = TableValue(Table, Row, i);
            Diff = CompareBytes(&Previous, &Current);
        }

        if (Diff >= 0)
            return false;
    }

    return true;
}

static uint64_t
TableBound(table* Table, byteview* Key, uint32_t KeyCount, bool Upper)
{
    DASSERT(KeyCount <= Table->KeyCount);

    uint64_t Begin = 0;
    uint64_t End = Table->RowCount;

    while (Begin < End) {
        uint64_t Middle = Begin + (End - Begin) / 2;
        int Diff = 0;

        for (uint32_t i = 0; i < KeyCount && !Diff; ++i) {
            byteview Value = TableValue(Table, Middle, i);
            Diff = CompareBytes(&Value, Key + i);
        }

        if (Diff < 0 || (Upper && !Diff)) {
            Begin = Middle + 1;
        } else {
            End = Middle;
        }
    }

    return Begin;
}

static uint64_t
TableMerge(table* Table, uint64_t Old, uint64_t OldCount, uint64_t New, uint64_t NewCount, uint64_t Top, bool Final)
{
    uint32_t Columns = Table->ColumnCount;
    uint64_t Out = Top;

    while (OldCount || NewCount) {
        int Diff = !OldCount ? -1 : !NewCount ? 1 : 0;

        for (uint32_t i = 0; i < Table->KeyCount && !Diff; ++i) {
            Diff = CompareBytes(Table->Cells + (Old + OldCount - 1) * Columns + i,
                                Table->Cells + (New + NewCount - 1) * Columns + i);
        }

        uint64_t From = 0;
        if (Diff > 0) {
            From = Old + --OldCount;
        } else {
            From = New + --NewCount;
            OldCount -= !Diff;
        }

        if (Final && Table->Deleted[From])
            continue;

        --Out;
        memmove(Table->Cells + Out * Columns, Table->Cells + From * Columns, Columns * sizeof(byteview));
        Table->Deleted[Out] = Table->Deleted[From];
    }

    return Top - Out;
}

static uint64_t
TableSortTail(table* Table, uint64_t Begin, uint64_t End)
{
    if (End - Begin < 2)
        return End - Begin;

    uint64_t Middle = Begin + (End - Begin) / 2;
    uint64_t Left = TableSortTail(Table, Begin, Middle);
    uint64_t Right = TableSortTail(Table, Middle, End);
    uint64_t Top = Table->RowCount + End - Table->SortedCount;
    uint64_t Count = TableMerge(Table, Begin, Left, Middle, Right, Top, false);
    uint32_t Columns = Table->ColumnCount;
    memcpy(Table->Cells + Begin * Columns, Table->Cells + (Top - Count) * Columns, Count * Columns * sizeof(byteview));
    memcpy(Table->Deleted + Begin, Table->Deleted + Top - Count, Count);

    return Count;
}

static void
TableSort(table* Table)
{
    uint64_t Sorted = Table->SortedCount;
    uint64_t Rows = Table->RowCount;
    if (Sorted == Rows)
        return;

    DASSERT(Table->RowCapacity >= Rows + Rows - Sorted);

    uint32_t Columns = Table->ColumnCount;
    uint64_t Tail = TableSortTail(Table, Sorted, Rows);
    memcpy(Table->Cells + Rows * Columns, Table->Cells + Sorted * Columns, Tail * Columns * sizeof(byteview));
    memcpy(Table->Deleted + Rows, Table->Deleted + Sorted, Tail);

    uint64_t Top = Sorted + Tail;
    uint64_t Count = TableMerge(Table, 0, Sorted, Rows, Tail, Top, true);
    memmove(Table->Cells, Table->Cells + (Top - Count) * Columns, Count * Columns * sizeof(byteview));
    memmove(Table->Deleted, Table->Deleted + Top - Count, Count);
    Table->RowCount = Count;
    Table->SortedCount = Count;
}

static void
TableFind(table* Table, byteview* Key, uint32_t KeyCount, uint64_t* Begin, uint64_t* End)
{
    TableSort(Table);
    *Begin = TableBound(Table, Key, KeyCount, false);
    *End = TableBound(Table, Key, KeyCount, true);
}

static bool
TableReserve(table* Table, alloc* Alloc, uint64_t Extra)
{
    uint64_t Rows = Table->RowCount + 1;
    uint64_t Count = Rows + Rows - Table->SortedCount;
    bool Grow = !Table->Cells || Count > Table->RowCapacity;
    uint64_t Capacity = Count * 2 > TABLE_ROW_CAPACITY_MIN ? Count * 2 : TABLE_ROW_CAPACITY_MIN;
    uint64_t Need = Grow ? Capacity * (Table->ColumnCount * sizeof(byteview) + 1) : 0;
    if (!TableFits(Alloc, Need + Extra, 1))
        return false;

    if (!Grow)
        return true;

    byteview* Cells = PUSH_ALLOC_UNINITIALIZED(Alloc, byteview, Capacity * Table->ColumnCount);
    uint8_t* Deleted = PUSH_ALLOC(Alloc, uint8_t, Capacity);

    for (uint64_t Row = 0; Row < Table->RowCount; ++Row) {
        for (uint32_t i = 0; i < Table->ColumnCount; ++i)
            Cells[Row * Table->ColumnCount + i] = TableValue(Table, Row, i);
    }

    if (Table->Deleted)
        memcpy(Deleted, Table->Deleted, Table->RowCount);

    Table->Cells = Cells;
    Table->Deleted = Deleted;
    Table->RowCapacity = Capacity;
    Table->FileCells = nullptr;
    Table->FileHeap = nullptr;

    return true;
}

static bool
TablePut(table* Table, alloc* Alloc, byteview* Values)
{
    uint64_t Extra = alignof(uint64_t) * Table->ColumnCount;

    for (uint32_t i = 0; i < Table->ColumnCount; ++i)
        Extra += ALIGN_UP(Values[i].Size, alignof(uint64_t));

    if (!TableReserve(Table, Alloc, Extra))
        return false;

    Table->Deleted[Table->RowCount] = 0;
    byteview* Cells = Table->Cells + Table->RowCount++ * Table->ColumnCount;

    for (uint32_t i = 0; i < Table->ColumnCount; ++i) {
        uint8_t* Data = nullptr;
        if (Values[i].Size) {
            Data = PUSH_ALLOC_UNINITIALIZED(Alloc, uint8_t, Values[i].Size);
            memcpy(Data, Values[i].Data, Values[i].Size);
        }

        Cells[i] = byteview{Data, Values[i].Size};
    }

    return true;
}

static bool
TableDelete(table* Table, alloc* Alloc, byteview* Key)
{
    byteview Row[TABLE_COLUMN_CAPACITY];
    memcpy(Row, Key, Table->KeyCount * sizeof(byteview));
    memset(Row + Table->KeyCount, 0, (Table->ColumnCount - Table->KeyCount) * sizeof(byteview));
    if (!TablePut(Table, Alloc, Row))
        return false;

    Table->Deleted[Table->RowCount - 1] = 1;

    return true;
}

static bool
TableEncode(table* Table, alloc* Alloc, byteview* Out)
{
    TableSort(Table);

    uint64_t CellCount = Table->RowCount * Table->ColumnCount;
    uint64_t HeapSize = 0;

    for (uint64_t Row = 0; Row < Table->RowCount; ++Row) {
        for (uint32_t i = 0; i < Table->ColumnCount; ++i)
            HeapSize += TableValue(Table, Row, i).Size;
    }

    if (HeapSize > UINT32_MAX)
        return false;

    uint64_t Size = sizeof(table_header) + CellCount * sizeof(table_cell) + HeapSize;
    if (!TableFits(Alloc, Size, 1))
        return false;

    uint8_t* Data = PushAllocUninitialized(Alloc, 1, Size, alignof(table_header));
    table_header* Header = (table_header*)Data;
    *Header = table_header{TABLE_MAGIC, TABLE_VERSION, Table->ColumnCount, Table->KeyCount, Table->RowCount, HeapSize};

    table_cell* Cells = (table_cell*)(Header + 1);
    uint8_t* Heap = (uint8_t*)(Cells + CellCount);
    uint64_t Offset = 0;

    for (uint64_t Row = 0; Row < Table->RowCount; ++Row) {
        for (uint32_t i = 0; i < Table->ColumnCount; ++i) {
            byteview Value = TableValue(Table, Row, i);
            *Cells++ = table_cell{(uint32_t)Offset, (uint32_t)Value.Size};
            if (Value.Size)
                memcpy(Heap + Offset, Value.Data, Value.Size);

            Offset += Value.Size;
        }
    }

    *Out = byteview{Data, Size};

    return true;
}

static bool
TableSave(table* Table, alloc* Alloc, const char* Path)
{
    char Temp[SAVE_PATH_CAPACITY];
    int Count = snprintf(Temp, sizeof(Temp), "%s.tmp", Path);
    if (Count < 0 || Count >= SAVE_PATH_CAPACITY)
        return false;

    uint8_t* Mark = Alloc->At;
    byteview Encoded{};
    bool Saved = TableEncode(Table, Alloc, &Encoded) && SaveFileWrite(Temp, Path, Encoded.Data, Encoded.Size);
    Alloc->At = Mark;

    return Saved;
}
