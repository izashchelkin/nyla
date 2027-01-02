static uint64_t
CopyRowBytes(frame_copy* Copy)
{
    uint64_t Bytes = (uint64_t)Copy->Width * 4;

    return Copy->Kind == FrameCopy_Shrunk ? Bytes * Copy->Taps * Copy->Taps : Bytes;
}

static void
RenderCopyRow(frame_copy* Copy, uint32_t Y)
{
    uint32_t* Out = (uint32_t*)(Copy->Target + (uint64_t)Y * Copy->TargetPitch);

    switch (Copy->Kind) {
    case FrameCopy_Raw: {
        memcpy(Out, Copy->Source + (uint64_t)Y * Copy->SourcePitch, (uint64_t)Copy->Width * 4);
    } break;

    case FrameCopy_Scaled: {
        float LogicalY = Copy->OffsetY + ((float)Y + 0.5f) / Copy->Scale;
        int32_t BufferY = CLAMP((int32_t)(Copy->SourceY + LogicalY * Copy->StepY), 0, (int32_t)Copy->SourceHeight - 1);
        uint32_t* In = (uint32_t*)(Copy->Source + (uint64_t)BufferY * Copy->SourcePitch);

        for (uint32_t x = 0; x < Copy->Width; ++x) {
            float LogicalX = Copy->OffsetX + ((float)x + 0.5f) / Copy->Scale;
            int32_t BufferX = CLAMP((int32_t)(Copy->SourceX + LogicalX * Copy->StepX), 0, (int32_t)Copy->SourceWidth - 1);
            Out[x] = In[BufferX];
        }
    } break;

    case FrameCopy_Shrunk: {
        uint32_t Taps = Copy->Taps;
        uint32_t Weight = (65536 + Taps * Taps - 1) / (Taps * Taps);
        uint32_t* Rows[SHRINK_TAPS];
        for (uint32_t i = 0; i < Taps; ++i) {
            float LogicalY = Copy->OffsetY + ((float)Y + ((float)i + 0.5f) / (float)Taps) / Copy->Scale;
            int32_t BufferY = CLAMP((int32_t)(Copy->SourceY + LogicalY * Copy->StepY), 0, (int32_t)Copy->SourceHeight - 1);
            Rows[i] = (uint32_t*)(Copy->Source + (uint64_t)BufferY * Copy->SourcePitch);
        }

        double StepX = (double)Copy->StepX / ((double)Copy->Scale * Taps);
        double StartX = (double)Copy->SourceX + (double)Copy->OffsetX * (double)Copy->StepX + StepX * 0.5;
        uint64_t Step = (uint64_t)(StepX * 4294967296.0);
        uint64_t At = (uint64_t)(MAX(StartX, 0.0) * 4294967296.0);
        for (uint32_t x = 0; x < Copy->Width; ++x) {
            uint32_t Even = 0;
            uint32_t Odd = 0;
            for (uint32_t i = 0; i < Taps; ++i, At += Step) {
                uint32_t BufferX = MIN((uint32_t)(At >> 32), Copy->SourceWidth - 1);
                for (uint32_t j = 0; j < Taps; ++j) {
                    Even += Rows[j][BufferX] & 0x00FF00FFu;
                    Odd += (Rows[j][BufferX] >> 8) & 0x00FF00FFu;
                }
            }

            uint32_t Pixel = ((Even & 0xFFFF) * Weight + 0x8000) >> 16;
            Pixel |= ((Odd & 0xFFFF) * Weight + 0x8000) >> 16 << 8;
            Pixel |= ((Even >> 16) * Weight + 0x8000) >> 16 << 16;
            Pixel |= ((Odd >> 16) * Weight + 0x8000) >> 16 << 24;
            Out[x] = Pixel;
        }
    } break;
    }
}

#define COPY_CLOCK_BYTES (32 << 10)

static bool
RenderCopyPaced(uint64_t DueNs)
{
    uint64_t Left = 0;
    for (uint32_t i = App->CopiesDone; i < App->CopiesCount; ++i) {
        frame_copy* Copy = &App->Copies[i];
        Left += CopyRowBytes(Copy) * (Copy->Height - Copy->Row);
    }

    uint64_t Begin = GetMonoTimeNanos();
    uint64_t CursorNs = UINT64_MAX;
    bool Held = CursorHeld();
    if (App->CursorScheduled && !Held) {
        uint64_t Clock = PresentClockNs();
        CursorNs = Begin + (App->CursorAt > Clock ? App->CursorAt - Clock : 0);
    }

    uint64_t Total = Left;
    uint64_t Now = Begin;
    uint64_t Unread = 0;
    while (App->CopiesDone < App->CopiesCount) {
        frame_copy* Copy = &App->Copies[App->CopiesDone];
        if (Copy->Row == Copy->Height) {
            ++App->CopiesDone;
            continue;
        }

        RenderCopyRow(Copy, Copy->Row++);
        Left -= CopyRowBytes(Copy);
        Unread += CopyRowBytes(Copy);
        if (Left && Unread < COPY_CLOCK_BYTES)
            continue;

        Unread = 0;
        Now = GetMonoTimeNanos();

        bool Early = Now + (uint64_t)((float)Left * App->CopyByteNs) < DueNs;
        if (Left && (Now >= CursorNs || ((Early || Held) && IoUringEventWaiting())))
            break;
    }

    if (Total > Left) {
        float Measured = (float)(Now - Begin) / (float)(Total - Left);
        App->CopyByteNs += (Measured - App->CopyByteNs) / 8;
    }

    if (Left)
        return false;

    App->CopiesDone = 0;
    App->CopiesCount = 0;

    return true;
}

static void
RenderQueueRects(uint8_t* Target, uint32_t Stride, uint8_t* Source, uint32_t Pitch, rect* Rects, uint32_t Count)
{
    for (uint32_t i = 0; i < Count; ++i) {
        rect Area = RectClip(Rects[i], App->Screen.Width, App->Screen.Height);
        DASSERT(App->CopiesCount < FRAME_COPIES);

        frame_copy* Copy = &App->Copies[App->CopiesCount++];
        *Copy = frame_copy{};
        Copy->Kind        = FrameCopy_Raw;
        Copy->Width       = Area.Width;
        Copy->Height      = Area.Width ? Area.Height : 0;
        Copy->SourcePitch = Pitch;
        Copy->TargetPitch = Stride;
        Copy->Source      = Source + (uint64_t)Area.Y * Pitch + (uint64_t)Area.X * 4;
        Copy->Target      = Target + (uint64_t)Area.Y * Stride + (uint64_t)Area.X * 4;
    }
}

static rect
RenderPhysicalRect(rect Logical)
{
    uint32_t Scale = ScreenScale(&App->Screen);
    int32_t X = (int32_t)floor((double)Logical.X * Scale / 120);
    int32_t Y = (int32_t)floor((double)Logical.Y * Scale / 120);
    int32_t Right = (int32_t)ceil(((double)Logical.X + Logical.Width) * Scale / 120);
    int32_t Bottom = (int32_t)ceil(((double)Logical.Y + Logical.Height) * Scale / 120);

    return RectClip(rect{X, Y, (uint32_t)MAX(Right - X, 0), (uint32_t)MAX(Bottom - Y, 0)}, App->Screen.Width, App->Screen.Height);
}
