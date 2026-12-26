#define ALSAFN(name) ((decltype(&name))(dlsym(AudioBackend->Lib, #name)))

#define AUDIO_BACKEND_MAX_FRAMES_PER_WRITE 512
#define AUDIO_BACKEND_MAX_CHANNELS 8

struct audio_platform
{
    snd_pcm_t* Pcm;

    uint32_t SampleRate;
    uint32_t Channels;

    thread   Thread;
    bool     ThreadStarted;
    uint32_t Running;

    int16_t Scratch[AUDIO_BACKEND_MAX_FRAMES_PER_WRITE * AUDIO_BACKEND_MAX_CHANNELS];

    void* Lib;
};

static audio_platform* AudioBackend;

static void
AudioBackendThread(void*)
{
    auto PcmRecover = ALSAFN(snd_pcm_recover);
    auto PcmAvail = ALSAFN(snd_pcm_avail);
    auto PcmWritei = ALSAFN(snd_pcm_writei);
    auto PcmWait = ALSAFN(snd_pcm_wait);

    while (AtomicLoad32(&AudioBackend->Running)) {
        snd_pcm_sframes_t Avail = PcmAvail(AudioBackend->Pcm);
        if (Avail < 0) {
            if (PcmRecover(AudioBackend->Pcm, (int)Avail, 1) < 0)
                break;

            continue;
        }

        if (Avail == 0) {
            int Rc = PcmWait(AudioBackend->Pcm, 100);
            if (Rc < 0 && PcmRecover(AudioBackend->Pcm, Rc, 1) < 0)
                break;

            continue;
        }

        uint32_t Want = (uint32_t)Avail;
        if (Want > AUDIO_BACKEND_MAX_FRAMES_PER_WRITE)
            Want = AUDIO_BACKEND_MAX_FRAMES_PER_WRITE;

        AudioMix(AudioBackend->Scratch, Want);

        uint8_t* p = (uint8_t*)AudioBackend->Scratch;
        uint32_t FramesLeft = Want;
        uint32_t FrameSize = AudioBackend->Channels * sizeof(int16_t);

        while (FramesLeft > 0 && AtomicLoad32(&AudioBackend->Running)) {
            snd_pcm_sframes_t Written = PcmWritei(AudioBackend->Pcm, p, FramesLeft);
            if (Written < 0) {
                if (PcmRecover(AudioBackend->Pcm, (int)Written, 1) < 0)
                    return;

                break;
            }

            FramesLeft -= (uint32_t)Written;
            p += (size_t)Written * FrameSize;
        }
    }
}

static bool
AudioBackendInit(audio_backend_settings* Settings)
{
    if (Settings->Channels > AUDIO_BACKEND_MAX_CHANNELS)
        return false;

    AudioBackend = PUSH_ALLOC(&PermanentAlloc, audio_platform, 1);
    AudioBackend->SampleRate = Settings->SampleRate;
    AudioBackend->Channels = Settings->Channels;

    AudioBackend->Lib = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL);
    if (!AudioBackend->Lib) {
        LOG("Audio: libasound.so.2 not found");

        return false;
    }

    int Res = ALSAFN(snd_pcm_open)(&AudioBackend->Pcm, "default", SND_PCM_STREAM_PLAYBACK, 0);
    if (Res != 0) {
        LOG("Audio: snd_pcm_open: %s", ALSAFN(snd_strerror)(Res));

        return false;
    }

    Res = ALSAFN(snd_pcm_set_params)(AudioBackend->Pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED,
                                     Settings->Channels, Settings->SampleRate, 1, Settings->LatencyUs);
    if (Res != 0) {
        LOG("Audio: snd_pcm_set_params: %s", ALSAFN(snd_strerror)(Res));

        return false;
    }

    AtomicStore32(&AudioBackend->Running, 1);
    ThreadInit(&AudioBackend->Thread, AudioBackendThread, 0);
    AudioBackend->ThreadStarted = true;

    LOG("Audio: ALSA %u Hz, %u ch", Settings->SampleRate, Settings->Channels);

    return true;
}

#undef ALSAFN

static void
AudioBootstrap(uint32_t SampleRate, uint32_t Channels, uint32_t LatencyUs)
{
    AudioInit(SampleRate, Channels, LatencyUs, AudioBackendInit);
}
