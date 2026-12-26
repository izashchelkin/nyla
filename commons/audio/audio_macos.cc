struct audio_platform
{
    AudioQueueRef Queue;
    uint32_t      Frames;
    uint32_t      Channels;
    uint32_t      Running;
};

static audio_platform* AudioBackend;

static void
AudioBackendWrite(void* userdata, AudioQueueRef queue, AudioQueueBufferRef buffer)
{
    audio_platform* backend = (audio_platform*)userdata;
    if (!AtomicLoad32(&backend->Running))
        return;

    AudioMix((int16_t*)buffer->mAudioData, backend->Frames);
    buffer->mAudioDataByteSize = backend->Frames * backend->Channels * sizeof(int16_t);
    AudioQueueEnqueueBuffer(queue, buffer, 0, nullptr);
}

static void
AudioBackendShutdown()
{
    if (!AudioBackend)
        return;

    AtomicStore32(&AudioBackend->Running, 0);

    if (AudioBackend->Queue) {
        AudioQueueStop(AudioBackend->Queue, true);
        AudioQueueDispose(AudioBackend->Queue, true);
    }

    AudioBackend = nullptr;
}

static bool
AudioBackendInit(audio_backend_settings* settings)
{
    if (!settings->SampleRate)
        return false;

    if (!settings->Channels || settings->Channels > 8)
        return false;

    AudioBackend = PUSH_ALLOC(&PermanentAlloc, audio_platform, 1);
    AudioBackend->Channels = settings->Channels;

    uint64_t frames = (uint64_t)settings->SampleRate * settings->LatencyUs / 3'000'000;
    AudioBackend->Frames = (uint32_t)MAX(64ull, MIN(frames, 4096ull));

    AudioStreamBasicDescription format = AudioStreamBasicDescription{};
    format.mSampleRate = settings->SampleRate;
    format.mFormatID = kAudioFormatLinearPCM;
    format.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
    format.mBytesPerPacket = settings->Channels * sizeof(int16_t);
    format.mFramesPerPacket = 1;
    format.mBytesPerFrame = format.mBytesPerPacket;
    format.mChannelsPerFrame = settings->Channels;
    format.mBitsPerChannel = 16;

    OSStatus result =
        AudioQueueNewOutput(&format, AudioBackendWrite, AudioBackend, nullptr, nullptr, 0, &AudioBackend->Queue);
    if (result == noErr) {
        AtomicStore32(&AudioBackend->Running, 1);

        for (uint32_t i = 0; i < 3 && result == noErr; ++i) {
            AudioQueueBufferRef buffer;
            result =
                AudioQueueAllocateBuffer(AudioBackend->Queue, AudioBackend->Frames * format.mBytesPerFrame, &buffer);
            if (result == noErr) {
                AudioMix((int16_t*)buffer->mAudioData, AudioBackend->Frames);
                buffer->mAudioDataByteSize = AudioBackend->Frames * format.mBytesPerFrame;
                result = AudioQueueEnqueueBuffer(AudioBackend->Queue, buffer, 0, nullptr);
            }
        }
    }

    if (result == noErr)
        result = AudioQueueStart(AudioBackend->Queue, nullptr);

    if (result != noErr) {
        LOG("Audio: AudioQueue failed: %d", (int)result);
        AudioBackendShutdown();

        return false;
    }

    return true;
}

static void
AudioBootstrap(uint32_t sampleRate, uint32_t channels, uint32_t latencyUs)
{
    AudioInit(sampleRate, channels, latencyUs, AudioBackendInit);
}
