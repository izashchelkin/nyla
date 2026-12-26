struct audio_platform
{
    IMMDeviceEnumerator* Enumerator;
    IMMDevice*           Device;
    IAudioClient*        Client;
    IAudioRenderClient*  Render;
    HANDLE               Event;

    uint32_t SampleRate;
    uint32_t Channels;
    UINT32   BufferFrames;

    thread   Thread;
    bool     ThreadStarted;
    uint32_t Running;
};

static audio_platform* AudioBackend;

static void
AudioBackendThread(void*)
{
    while (AtomicLoad32(&AudioBackend->Running)) {
        DWORD Wait = WaitForSingleObject(AudioBackend->Event, 200);

        if (!AtomicLoad32(&AudioBackend->Running))
            break;

        if (Wait != WAIT_OBJECT_0)
            continue;

        UINT32 Padding = 0;
        if (FAILED(AudioBackend->Client->GetCurrentPadding(&Padding)))
            continue;

        UINT32 Avail = AudioBackend->BufferFrames - Padding;
        if (Avail == 0)
            continue;

        BYTE* Buffer = 0;
        if (FAILED(AudioBackend->Render->GetBuffer(Avail, &Buffer)))
            continue;

        AudioMix((int16_t*)Buffer, Avail);

        AudioBackend->Render->ReleaseBuffer(Avail, 0);
    }
}

static bool
AudioBackendInit(audio_backend_settings* Settings)
{
    HRESULT Hr = CoInitializeEx(0, COINIT_MULTITHREADED);
    if (FAILED(Hr) && Hr != RPC_E_CHANGED_MODE) {
        LOG("Audio: CoInitializeEx failed (0x%08x)", (unsigned)Hr);

        return false;
    }

    AudioBackend = PUSH_ALLOC(&PermanentAlloc, audio_platform, 1);
    AudioBackend->SampleRate = Settings->SampleRate;
    AudioBackend->Channels = Settings->Channels;

    Hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), 0, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                          (void**)&AudioBackend->Enumerator);
    if (FAILED(Hr)) {
        LOG("Audio: MMDeviceEnumerator unavailable (0x%08x)", (unsigned)Hr);

        return false;
    }

    Hr = AudioBackend->Enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &AudioBackend->Device);
    if (FAILED(Hr)) {
        LOG("Audio: no default output device (0x%08x)", (unsigned)Hr);

        return false;
    }

    WAVEFORMATEX Format{
        .wFormatTag = WAVE_FORMAT_PCM,
        .nChannels = (WORD)Settings->Channels,
        .nSamplesPerSec = Settings->SampleRate,
        .nAvgBytesPerSec = Settings->SampleRate * Settings->Channels * 2,
        .nBlockAlign = (WORD)(Settings->Channels * 2),
        .wBitsPerSample = 16,
        .cbSize = 0,
    };

    REFERENCE_TIME Duration = (REFERENCE_TIME)Settings->LatencyUs * 10;
    DWORD Flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                  AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;

    for (int Attempt = 0; Attempt < 5; ++Attempt) {
        if (AudioBackend->Client) {
            AudioBackend->Client->Release();
            AudioBackend->Client = 0;
        }

        Hr = AudioBackend->Device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, 0, (void**)&AudioBackend->Client);
        if (FAILED(Hr)) {
            LOG("Audio: IAudioClient activation failed (0x%08x)", (unsigned)Hr);

            return false;
        }

        Hr = AudioBackend->Client->Initialize(AUDCLNT_SHAREMODE_SHARED, Flags, Duration, 0, &Format, 0);
        if (Hr != AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED)
            break;

        UINT32 AlignedFrames = 0;
        AudioBackend->Client->GetBufferSize(&AlignedFrames);
        Duration = (REFERENCE_TIME)((10000000.0 * AlignedFrames) / Settings->SampleRate + 0.5);
    }

    if (FAILED(Hr)) {
        LOG("Audio: IAudioClient::Initialize failed (0x%08x)", (unsigned)Hr);

        return false;
    }

    Hr = AudioBackend->Client->GetBufferSize(&AudioBackend->BufferFrames);
    if (FAILED(Hr)) {
        LOG("Audio: GetBufferSize failed (0x%08x)", (unsigned)Hr);

        return false;
    }

    if (AudioBackend->BufferFrames == 0) {
        LOG("Audio: GetBufferSize failed (0x%08x)", (unsigned)Hr);

        return false;
    }

    AudioBackend->Event = CreateEventW(0, FALSE, FALSE, 0);
    if (!AudioBackend->Event) {
        LOG("Audio: CreateEvent failed");

        return false;
    }

    Hr = AudioBackend->Client->SetEventHandle(AudioBackend->Event);
    if (FAILED(Hr)) {
        LOG("Audio: SetEventHandle failed (0x%08x)", (unsigned)Hr);

        return false;
    }

    Hr = AudioBackend->Client->GetService(__uuidof(IAudioRenderClient), (void**)&AudioBackend->Render);
    if (FAILED(Hr)) {
        LOG("Audio: IAudioRenderClient unavailable (0x%08x)", (unsigned)Hr);

        return false;
    }

    AtomicStore32(&AudioBackend->Running, 1);

    Hr = AudioBackend->Client->Start();
    if (FAILED(Hr)) {
        LOG("Audio: IAudioClient::Start failed (0x%08x)", (unsigned)Hr);
        AtomicStore32(&AudioBackend->Running, 0);

        return false;
    }

    ThreadInit(&AudioBackend->Thread, AudioBackendThread, 0);
    AudioBackend->ThreadStarted = true;

    LOG("Audio: WASAPI %u Hz, %u ch, %u-frame buffer", Settings->SampleRate, Settings->Channels,
        AudioBackend->BufferFrames);

    return true;
}

static void
AudioBootstrap(uint32_t SampleRate, uint32_t Channels, uint32_t LatencyUs)
{
    AudioInit(SampleRate, Channels, LatencyUs, AudioBackendInit);
}
