#pragma once

namespace dspcore
{
    struct StereoFrame { float l = 0.0f, r = 0.0f; };

    /** Where a pad voice gets its raw audio (design 6.4). Milestone 6 has one implementation,
        SampleReader; a drum-synth source plugs in here later, before the shared lo-fi, filter,
        envelope and pan stages. */
    class PadSource
    {
    public:
        virtual ~PadSource() = default;
        virtual StereoFrame next() noexcept DSPCORE_NONBLOCKING = 0;
        virtual bool finished() const noexcept DSPCORE_NONBLOCKING = 0;
        /** Output samples left before the source runs out, at its current rate (the sample-end fade). */
        virtual double remaining() const noexcept DSPCORE_NONBLOCKING = 0;
    };

    /** Reads a SampleBuffer forwards with 4-point 3rd-order Hermite interpolation. The read direction
        is fixed forward (design 6.4: reverse is a later group's amendment). It never frees or
        replaces its buffer: a voice keeps reading the buffer it started on. */
    class SampleReader final : public PadSource
    {
    public:
        void start (const SampleBuffer* buffer, double startFrame, double stepFrames) noexcept DSPCORE_NONBLOCKING;
        void stop() noexcept DSPCORE_NONBLOCKING;
        void setStep (double stepFrames) noexcept DSPCORE_NONBLOCKING { step = stepFrames; }
        const SampleBuffer* buffer() const noexcept { return buf; }

        StereoFrame next() noexcept DSPCORE_NONBLOCKING override;
        bool finished() const noexcept DSPCORE_NONBLOCKING override;
        double remaining() const noexcept DSPCORE_NONBLOCKING override;

    private:
        const SampleBuffer* buf = nullptr;
        double pos = 0.0, step = 1.0;
        int frames = 0;
    };

    /** What a note-on hands a voice. */
    struct PadNote
    {
        const SampleBuffer* buffer = nullptr;
        double startFrame = 0.0;
        double pitchFactor = 1.0;     // 2^(semitones/12)
        float velocityGain = 1.0f;
        double attackSeconds = 0.0;
        double decaySeconds = 10.0;
        bool wholeSample = true;      // decay at its maximum: sustain 1, the sample plays out
        float cutoffHz = 20000.0f;
        float q = 0.7071f;
    };

    /** One pad voice: source, lo-fi, TPT low-pass, our linear envelope (Amendment 3), velocity, steal fade (spec 3.1).
        Level, pan and mute are per pad and live in the device. Audio-thread methods are noexcept. */
    class PadVoice
    {
    public:
        static constexpr double releaseSeconds = 0.005;   // choke and mute release; also the sample-end fade (spec 3.1, Amendment 12)
        static constexpr float stealFadeSeconds = 0.003f; // spec 3.1: third hit

        void prepare (double sampleRate, int maxBlock, SampleStore& store, int readerIndex);
        void setReaderIndex (int index) noexcept DSPCORE_NONBLOCKING;

        void begin (const PadNote& note) noexcept DSPCORE_NONBLOCKING;
        void release() noexcept DSPCORE_NONBLOCKING;     // 5 ms envelope release
        void steal() noexcept DSPCORE_NONBLOCKING;       // 3 ms linear fade, then idle
        void stop() noexcept DSPCORE_NONBLOCKING;        // idle now, reader slot cleared

        void setPitchFactor (double factor) noexcept DSPCORE_NONBLOCKING;
        void setFilter (float cutoffHz, float q) noexcept DSPCORE_NONBLOCKING;

        /** One output sample, before level, pan and mute. `lofiMix` 0..1 blends the lo-fi stage in. */
        StereoFrame process (float lofiMix) noexcept DSPCORE_NONBLOCKING;

        bool active() const noexcept { return isActive; }
        bool fading() const noexcept { return isFading; }
        bool releasing() const noexcept { return isReleasing; }
        const SampleBuffer* buffer() const noexcept { return reader.buffer(); }
        uint64_t order = 0;     // the device's note counter at begin(): smaller is older

    private:
        SampleReader reader;
        PadSource* source = &reader;
        juce::dsp::StateVariableTPTFilter<float> filter;
        std::array<RateHold, 2> hold;
        LinearEnvelope envelope;
        SampleStore* store = nullptr;
        double fs = 48000.0, fileRatio = 1.0;
        int readerIndex = 0;
        int fadeSteps = 144;
        double endFadeSamples = 240.0;   // releaseSeconds x fs
        float velocityGain = 1.0f, fadeGain = 1.0f, cutoffCeiling = 21600.0f;
        int fadeCounter = 0;
        bool isActive = false, isFading = false, isReleasing = false, heardEnvelope = false;
    };
}
