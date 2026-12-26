#define AUDIO_HEADLESS_FRAMES_PER_WRITE 512
#define AUDIO_HEADLESS_MAX_CHANNELS 8

struct audio_platform
{
    uint32_t SampleRate;
    uint32_t Channels;

    thread   Thread;
    bool     ThreadStarted;
    uint32_t Running;

    int16_t Scratch[AUDIO_HEADLESS_FRAMES_PER_WRITE * AUDIO_HEADLESS_MAX_CHANNELS];
};

static audio_platform* AudioBackend;

static void
AudioBackendThread(void*)
{
    while (AtomicLoad32(&AudioBackend->Running)) {
        AudioMix(AudioBackend->Scratch, AUDIO_HEADLESS_FRAMES_PER_WRITE);

        uint64_t Us = (uint64_t)AUDIO_HEADLESS_FRAMES_PER_WRITE * 1'000'000ull / AudioBackend->SampleRate;
        SleepMicros(Us);
    }
}

static bool
AudioBackendInit(audio_backend_settings* Settings)
{
    if (Settings->SampleRate == 0)
        return false;

    if (Settings->Channels == 0 || Settings->Channels > AUDIO_HEADLESS_MAX_CHANNELS)
        return false;

    AudioBackend = PUSH_ALLOC(&PermanentAlloc, audio_platform, 1);
    AudioBackend->SampleRate = Settings->SampleRate;
    AudioBackend->Channels = Settings->Channels;

    AtomicStore32(&AudioBackend->Running, 1);
    ThreadInit(&AudioBackend->Thread, AudioBackendThread, 0);
    AudioBackend->ThreadStarted = true;

    LOG("Audio: silent device %u Hz, %u ch (%u-frame writes)", Settings->SampleRate, Settings->Channels,
        AUDIO_HEADLESS_FRAMES_PER_WRITE);

    return true;
}

static void
AudioBootstrap(uint32_t SampleRate, uint32_t Channels, uint32_t LatencyUs)
{
    AudioInit(SampleRate, Channels, LatencyUs, AudioBackendInit);
}
