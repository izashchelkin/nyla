struct audio_backend_settings
{
    uint32_t SampleRate;
    uint32_t Channels;
    uint32_t LatencyUs;
};

#define AUDIO_MAX_VOICES 64
#define AUDIO_MAX_CLIPS 64

#define AUDIO_MIX_CHUNK_FRAMES 256
#define AUDIO_MIX_MAX_CHANNELS 8

struct audio_clip
{
    const int16_t* Samples;
    uint32_t       NumFrames;
    uint32_t       SampleRate;
    uint16_t       Channels;
};

struct audio_clip_handle
{
    uint32_t Gen;
    uint32_t Index;
};

struct audio_voice
{
    uint32_t Gen;
    uint32_t Index;
};

struct audio_play_desc
{
    float Volume;
    float Pan;
    float Pitch;
    bool  Loop;
    float LowpassHz;
};

struct audio_voice_data
{
    const int16_t* Samples;
    uint32_t       NumFrames;
    uint32_t       SampleRate;

    double Cursor;
    double Step;

    float    Volume;
    float    Pan;
    uint16_t Channels;
    bool     Loop;
    bool     Used;

    float Lowpass;
    float LpState[AUDIO_MIX_MAX_CHANNELS];

    uint32_t Gen;
};

struct audio_clip_slot
{
    audio_clip Clip;
    uint32_t   Gen;
    bool       Used;
};

struct audio_state
{
    audio_voice_data Voices[AUDIO_MAX_VOICES];
    audio_clip_slot  Clips[AUDIO_MAX_CLIPS];

    alloc    ClipScratch;
    mutex    Mutex;
    float    MasterVolume;
    uint32_t DeviceSampleRate;
    uint32_t DeviceChannels;
    uint32_t BackendReady;
};

static audio_state* Audio;

static inline float
AudioSoftClip(float x)
{
    float Knee = 0.80f;
    float Range = 1.0f - Knee;
    float a = AbsF32(x);
    if (a <= Knee)
        return x;

    float y = MulAdd32(Range, (a - Knee) / (a - Knee + Range), Knee);

    return (x < 0.0f) ? -y : y;
}

static void
AudioMix(int16_t* Out, uint32_t NumFrames)
{
    audio_state* S = Audio;

    MutexLock(&S->Mutex);

    uint32_t OutCh = S->DeviceChannels;
    if (OutCh == 0)
        OutCh = 1;

    if (OutCh > AUDIO_MIX_MAX_CHANNELS)
        OutCh = AUDIO_MIX_MAX_CHANNELS;

    float Master = S->MasterVolume;

    float Bus[AUDIO_MIX_CHUNK_FRAMES * AUDIO_MIX_MAX_CHANNELS];

    for (uint32_t Base = 0; Base < NumFrames; Base += AUDIO_MIX_CHUNK_FRAMES) {
        uint32_t Chunk = MIN(NumFrames - Base, (uint32_t)AUDIO_MIX_CHUNK_FRAMES);
        uint32_t Count = Chunk * OutCh;

        for (uint32_t i = 0; i < Count; ++i)
            Bus[i] = 0.0f;

        for (uint32_t Vi = 0; Vi < AUDIO_MAX_VOICES; ++Vi) {
            audio_voice_data* v = &S->Voices[Vi];
            if (!v->Used)
                continue;

            uint32_t Frames = v->NumFrames;
            uint32_t ClipCh = v->Channels;

            float Angle = (v->Pan + 1.0f) * 0.25f * (float)PI;
            float GainL = v->Volume * Master * cosf(Angle);
            float GainR = v->Volume * Master * sinf(Angle);

            uint32_t SrcChannels = MIN(ClipCh, (uint16_t)AUDIO_MIX_MAX_CHANNELS);

            for (uint32_t f = 0; f < Chunk; ++f) {
                if (v->Cursor >= (double)Frames) {
                    if (v->Loop) {
                        v->Cursor -= (double)Frames;
                    } else {
                        v->Used = false;
                        break;
                    }
                }

                uint32_t I0 = (uint32_t)v->Cursor;
                uint32_t I1 = (I0 + 1 < Frames) ? I0 + 1 : I0;
                float t = (float)(v->Cursor - (double)I0);

                float Src[AUDIO_MIX_MAX_CHANNELS];

                for (uint32_t Sc = 0; Sc < SrcChannels; ++Sc) {
                    float a = v->Samples[I0 * ClipCh + Sc];
                    float b = v->Samples[I1 * ClipCh + Sc];
                    float s = a + (b - a) * t;

                    v->LpState[Sc] += v->Lowpass * (s - v->LpState[Sc]);
                    Src[Sc] = v->LpState[Sc];
                }

                for (uint32_t c = 0; c < OutCh; ++c) {
                    uint32_t SrcCh;

                    if (ClipCh == 1)
                        SrcCh = 0;
                    else if (c < ClipCh)
                        SrcCh = c;
                    else
                        SrcCh = ClipCh - 1;

                    float Sample = Src[SrcCh];

                    float Gain;

                    if (OutCh >= 2)
                        Gain = (c == 0) ? GainL : (c == 1) ? GainR : 0.5f * (GainL + GainR);
                    else
                        Gain = 0.5f * (GainL + GainR);

                    Bus[f * OutCh + c] += Sample * Gain;
                }

                v->Cursor += v->Step;
            }
        }

        for (uint32_t i = 0; i < Count; ++i) {
            float Clipped = AudioSoftClip(Bus[i] / 32768.0f);
            int32_t s = (int32_t)(Clipped * 32767.0f);
            if (s > 32767)
                s = 32767;

            if (s < -32768)
                s = -32768;

            Out[Base * OutCh + i] = (int16_t)s;
        }
    }

    MutexUnlock(&S->Mutex);
}

static audio_voice
AudioAcquireVoice()
{
    audio_voice Result{};

    int Slot = -1;
    double LeastRemaining = 0.0;

    for (int pass = 0; pass < 2 && Slot < 0; ++pass) {
        for (uint32_t i = 0; i < AUDIO_MAX_VOICES; ++i) {
            audio_voice_data* v = &Audio->Voices[i];
            if (!v->Used) {
                Slot = (int)i;
                break;
            }

            if (v->Loop != (pass == 1))
                continue;

            double Remaining = ((double)v->NumFrames - v->Cursor) / MAX(v->Step, 1e-9);
            if (Slot < 0 || Remaining < LeastRemaining) {
                Slot = (int)i;
                LeastRemaining = Remaining;
            }
        }
    }

    if (Slot < 0)
        return Result;

    audio_voice_data* v = &Audio->Voices[Slot];
    ++v->Gen;
    v->Used = true;

    Result.Index = (uint32_t)Slot;
    Result.Gen = v->Gen;

    return Result;
}

static void
AudioInit(uint32_t SampleRate, uint32_t Channels, uint32_t LatencyUs,
          bool (*BackendInit)(audio_backend_settings*))
{
    if (Audio)
        return;

    Audio = PUSH_ALLOC(&PermanentAlloc, audio_state, 1);
    MutexInit(&Audio->Mutex);
    Audio->MasterVolume = 1.0f;
    Audio->DeviceSampleRate = SampleRate;
    Audio->DeviceChannels = Channels;

    audio_backend_settings Settings{
        .SampleRate = SampleRate,
        .Channels = Channels,
        .LatencyUs = LatencyUs,
    };

    Audio->BackendReady = BackendInit(&Settings) ? 1u : 0u;
    if (!Audio->BackendReady)
        LOG("Audio: running silent (no audio output)");
}

static audio_clip
AudioLoadWav(byteview WavBlob)
{
    audio_clip Clip{};

    parse_wav_result Parsed = ParseWavFile(WavBlob);
    if (!Parsed.Ok)
        return Clip;

    uint32_t FrameSize = Parsed.Fmt.NumChannels * sizeof(int16_t);
    uint64_t Frames = Parsed.Data.Size / FrameSize;
    if (!Frames || Frames > UINT32_MAX)
        return Clip;

    if (Parsed.Data.Size % FrameSize)
        return Clip;

    Clip.Samples = (const int16_t*)Parsed.Data.Data;
    Clip.NumFrames = (uint32_t)(Parsed.Data.Size / (Parsed.Fmt.NumChannels * sizeof(int16_t)));
    Clip.SampleRate = Parsed.Fmt.NumSamplesPerSec;
    Clip.Channels = Parsed.Fmt.NumChannels;

    return Clip;
}

static audio_clip_handle
AudioDeclareClip(const char* Path, alloc* Scratch)
{
    audio_clip_handle Result{};

    if (!Audio)
        return Result;

    if (!Path)
        return Result;

    MutexLock(&Audio->Mutex);

    bool Full = true;

    for (uint32_t i = 0; i < AUDIO_MAX_CLIPS; ++i)
        Full &= Audio->Clips[i].Used;

    MutexUnlock(&Audio->Mutex);

    if (Full) {
        LOG("Audio: clip table full, dropping '%s'", Path);

        return Result;
    }

    if (!Scratch) {
        if (!Audio->ClipScratch.Begin)
            Audio->ClipScratch = AllocAlloc(MEMCHUNK_SIZE);

        Scratch = &Audio->ClipScratch;
    }

    DASSERT(Scratch != &PermanentAlloc);

    uint8_t* SavedAt = Scratch->At;
    byteview Bytes{};
    if (!AssetRead(Scratch, Path, alignof(int16_t), &Bytes)) {
        LOG("Audio: cannot read '%s'", Path);

        return Result;
    }

    audio_clip Clip = AudioLoadWav(Bytes);
    if (!Clip.Samples) {
        Scratch->At = SavedAt;
        LOG("Audio: unsupported WAV '%s'", Path);

        return Result;
    }

    MutexLock(&Audio->Mutex);

    for (uint32_t i = 0; i < AUDIO_MAX_CLIPS; ++i) {
        audio_clip_slot* Slot = &Audio->Clips[i];
        if (Slot->Used)
            continue;

        uint64_t SampleCount = (uint64_t)Clip.NumFrames * Clip.Channels;
        uint64_t SampleSize = SampleCount * sizeof(int16_t);
        uint8_t* PermanentAt = ALIGN_UP(PermanentAlloc.At, (uint64_t)alignof(int16_t));
        if (PermanentAt > PermanentAlloc.End)
            break;

        if (SampleSize > (uint64_t)(PermanentAlloc.End - PermanentAt))
            break;

        int16_t* Samples = PUSH_ALLOC(&PermanentAlloc, int16_t, SampleCount);
        memcpy(Samples, Clip.Samples, SampleSize);
        Clip.Samples = Samples;
        ++Slot->Gen;
        Slot->Used = true;
        Slot->Clip = Clip;
        Result.Index = i;
        Result.Gen = Slot->Gen;
        break;
    }

    MutexUnlock(&Audio->Mutex);
    Scratch->At = SavedAt;

    if (Result.Gen)
        LOG("Audio: declared '%s' (%u frames @ %u Hz, %u ch)", Path, Clip.NumFrames, Clip.SampleRate,
            (unsigned)Clip.Channels);

    return Result;
}

static audio_clip
AudioResolveClip(audio_clip_handle Handle)
{
    audio_clip Clip{};

    if (!Audio)
        return Clip;

    if (!Handle.Gen || Handle.Index >= AUDIO_MAX_CLIPS)
        return Clip;

    MutexLock(&Audio->Mutex);

    audio_clip_slot* Slot = &Audio->Clips[Handle.Index];
    if (Slot->Used && Slot->Gen == Handle.Gen)
        Clip = Slot->Clip;

    MutexUnlock(&Audio->Mutex);

    return Clip;
}

static audio_voice
AudioPlay(audio_clip* Clip, audio_play_desc* Desc)
{
    audio_voice Result{};

    if (!Clip || !Desc)
        return Result;

    if (!Audio || !Audio->BackendReady || Audio->DeviceSampleRate == 0)
        return Result;

    if (!Clip->Samples)
        return Result;

    if (Clip->NumFrames == 0 || Clip->Channels == 0)
        return Result;

    MutexLock(&Audio->Mutex);

    audio_voice v = AudioAcquireVoice();
    if (v.Gen) {
        audio_voice_data* Data = &Audio->Voices[v.Index];

        Data->Samples = Clip->Samples;
        Data->NumFrames = Clip->NumFrames;
        Data->SampleRate = Clip->SampleRate;
        Data->Channels = Clip->Channels;
        Data->Cursor = 0.0;
        Data->Step =
            ((double)Clip->SampleRate / (double)Audio->DeviceSampleRate) * (double)CLAMP(Desc->Pitch, 0.25f, 4.0f);

        Data->Volume = CLAMP(Desc->Volume, 0.0f, 1.0f);
        Data->Pan = CLAMP(Desc->Pan, -1.0f, 1.0f);
        Data->Loop = Desc->Loop;

        Data->Lowpass = 1.0f;

        if (Desc->LowpassHz > 0.0f && Audio->DeviceSampleRate > 0) {
            float Fc = MIN(Desc->LowpassHz, 0.45f * (float)Audio->DeviceSampleRate);
            Data->Lowpass = 1.0f - expf(-2.0f * (float)PI * Fc / (float)Audio->DeviceSampleRate);
        }

        for (uint32_t c = 0; c < AUDIO_MIX_MAX_CHANNELS; ++c)
            Data->LpState[c] = 0.0f;

        Result = v;
    }

    MutexUnlock(&Audio->Mutex);

    return Result;
}

static audio_voice
AudioPlay(audio_clip Clip, audio_play_desc Desc)
{
    return AudioPlay(&Clip, &Desc);
}

static audio_voice
AudioPlay(audio_clip_handle Handle, audio_play_desc Desc)
{
    audio_clip Clip = AudioResolveClip(Handle);

    return AudioPlay(&Clip, &Desc);
}

static void
AudioStop(audio_voice v)
{
    if (!Audio)
        return;

    if (!v.Gen || v.Index >= AUDIO_MAX_VOICES)
        return;

    MutexLock(&Audio->Mutex);

    audio_voice_data* Data = &Audio->Voices[v.Index];
    if (Data->Used && Data->Gen == v.Gen)
        Data->Used = false;

    MutexUnlock(&Audio->Mutex);
}

static void
AudioSetVolume(audio_voice v, float Volume)
{
    if (!Audio)
        return;

    if (!v.Gen || v.Index >= AUDIO_MAX_VOICES)
        return;

    MutexLock(&Audio->Mutex);

    audio_voice_data* Data = &Audio->Voices[v.Index];
    if (Data->Used && Data->Gen == v.Gen)
        Data->Volume = CLAMP(Volume, 0.0f, 1.0f);

    MutexUnlock(&Audio->Mutex);
}

static void
AudioSetPitch(audio_voice v, float Pitch)
{
    if (!Audio)
        return;

    if (!v.Gen || v.Index >= AUDIO_MAX_VOICES)
        return;

    MutexLock(&Audio->Mutex);

    audio_voice_data* Data = &Audio->Voices[v.Index];
    if (Data->Used && Data->Gen == v.Gen)
        Data->Step = ((double)Data->SampleRate / (double)Audio->DeviceSampleRate) * (double)CLAMP(Pitch, 0.25f, 4.0f);

    MutexUnlock(&Audio->Mutex);
}

static bool
AudioIsPlaying(audio_voice v)
{
    if (!Audio)
        return false;

    if (!v.Gen || v.Index >= AUDIO_MAX_VOICES)
        return false;

    MutexLock(&Audio->Mutex);

    audio_voice_data* Data = &Audio->Voices[v.Index];
    bool Playing = Data->Used && Data->Gen == v.Gen;

    MutexUnlock(&Audio->Mutex);

    return Playing;
}

static void
AudioSetMasterVolume(float Volume)
{
    if (!Audio)
        return;

    MutexLock(&Audio->Mutex);
    Audio->MasterVolume = CLAMP(Volume, 0.0f, 1.0f);
    MutexUnlock(&Audio->Mutex);
}
