#pragma once

namespace dspcore
{
    class Clock;

    /** One effect slot (spec 2.1, 3.3, 4): engine of the current type -> dry/wet mix -> bypass crossfade.

        Every engine with a `make` in the table is created and prepared in prepare() (message thread);
        process() only switches between them. Values with no engine use the slot's PassThrough.
        Control values (type, six p-values, mix, bypass) are read every sample while a p-value glides and every
        32 samples when all are still (spec Amendment 11). */
    class FxSlot : public Device
    {
    public:
        explicit FxSlot (const FxRefs& r) : FxSlot (r, std::span<const FxKindRow> (fxKindTable)) {}

        /** `table` replaces the table of kinds (tests use stub engines). It must outlive the slot. */
        FxSlot (const FxRefs&, std::span<const FxKindRow> table);

        void prepare (double sampleRate, int maxBlock) override;
        void reset() noexcept override;
        void process (juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi) noexcept DSPCORE_NONBLOCKING override;

        /** The current kind's latency; safe from any thread. Bypass does not change it. */
        int latencySamples() const noexcept override { return reportedLatency.load(); }

        /** Host tempo for engines that sync to it. Audio thread, before process(). */
        void setBpm (double bpm) noexcept DSPCORE_NONBLOCKING { tempo = bpm; }

        /** Message thread, before prepare: read the tempo from this clock at every process() instead
            (the pads' sequencer clock, so synced engines follow the host or seq_tempo). Null stops it. */
        void followTempo (const Clock* clock) noexcept { tempoSource = clock; }

    private:
        /** A raised-cosine fade (FadeShape.h) of exactly `length` samples: sample k (0-based) is
            from + (to - from) shape((k + 1)/length), so the last one is exactly `to`. Counted in integers. */
        struct Fade
        {
            float value = 0.0f, from = 0.0f, to = 0.0f;
            int length = 0, position = 0;

            void snap (float v) noexcept { value = from = to = v; length = position = 0; }
            bool active() const noexcept { return position < length; }
            void retarget (float target, int samples) noexcept DSPCORE_NONBLOCKING;
            float next() noexcept DSPCORE_NONBLOCKING;
        };

        static constexpr int controlStep = 32;   // samples between control reads while no p-value glides
        static constexpr int maxChannels = 2;

        FxEngine* engineFor (int type) noexcept DSPCORE_NONBLOCKING;
        void initialiseState() noexcept;
        void updateControls() noexcept DSPCORE_NONBLOCKING;
        bool paramsGliding() const noexcept DSPCORE_NONBLOCKING;
        void advanceParams (int count) noexcept DSPCORE_NONBLOCKING;
        void switchType (int type) noexcept DSPCORE_NONBLOCKING;
        void processStep (juce::AudioBuffer<float>& audio, int offset, int count) noexcept DSPCORE_NONBLOCKING;
        void applyType (juce::dsp::AudioBlock<float> wet, juce::dsp::AudioBlock<float> input, int count, bool fading) noexcept DSPCORE_NONBLOCKING;
        void delayDry (juce::dsp::AudioBlock<float> in, juce::dsp::AudioBlock<float> dry, int count, bool fading) noexcept DSPCORE_NONBLOCKING;
        void applyBypass (juce::dsp::AudioBlock<float> wet, juce::dsp::AudioBlock<float> dry, int count) noexcept DSPCORE_NONBLOCKING;

        FxRefs refs;
        std::span<const FxKindRow> table;
        std::array<std::unique_ptr<FxEngine>, numFxTypes> engines;
        PassThrough passThrough;
        FxEngine* current = &passThrough;
        FxEngine* previous = nullptr;   // the engine fading out during a type change
        const Clock* tempoSource = nullptr;

        std::unique_ptr<juce::dsp::DryWetMixer<float>> mixer;   // wet latency 0: it gets the already-delayed dry
        std::unique_ptr<juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None>> dryDelay;
        juce::AudioBuffer<float> wetBuffer, oldBuffer, dryBuffer;
        std::array<juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>, numFxParams> smoothed;
        std::array<float, numFxParams> params {};
        std::array<float, controlStep> typeGains {}, bypassGains {};

        Fade typeFade, bypassFade;
        std::atomic<int> reportedLatency { 0 };
        double fs = 48000.0, tempo = 92.0;
        float lastMix = -1.0f;
        int currentLatency = 0, oldLatency = 0;   // dry delay now, and during a type fade the outgoing kind's
        int capacity = 0, typeSamples = 0, bypassSamples = 0, activeType = 0;
        bool lastBypass = false;
    };
}
