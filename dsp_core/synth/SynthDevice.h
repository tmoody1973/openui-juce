#pragma once

namespace dspcore
{
    /** One synth's 8 voices (spec 3.2). Writes the mono sum to both channels: this is the device's
        "pre-filter" output; SynthFilter is the next graph node. MIDI notes arrive already routed (spec 2.2);
        every note on the buffer plays. Velocity does not shape the sound (the spec gives it no role). */
    class SynthDevice final : public Device
    {
    public:
        static constexpr int numVoices = VoicePicker::numVoices;

        explicit SynthDevice (const SynthRefs& refs);

        void prepare (double sampleRate, int maxBlock) override;
        void reset() noexcept override;
        void process (juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi) noexcept DSPCORE_NONBLOCKING override;

        // Inspection, for tests.
        int numActive() const noexcept;
        bool voiceFading (int voice) const noexcept { return voices[(size_t) voice].fading(); }

    private:
        void setTargets() noexcept DSPCORE_NONBLOCKING;
        void renderRange (juce::AudioBuffer<float>& audio, int from, int to) noexcept DSPCORE_NONBLOCKING;
        void advanceSmoothers() noexcept DSPCORE_NONBLOCKING;
        void handleMidi (const juce::MidiMessageMetadata& event) noexcept DSPCORE_NONBLOCKING;
        VoiceNote makeNote (int note) const noexcept DSPCORE_NONBLOCKING;
        float oscGain (size_t o) const noexcept DSPCORE_NONBLOCKING;

        SynthRefs refs;
        std::array<SynthVoice, numVoices> voices;
        VoicePicker picker;
        std::array<juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>, 2> detune;
        std::array<juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative>, 2> level;
        std::array<float, 2> levelGain {};        // the level parameter as a gain; exactly 0 at the -60 dB floor ("off")
        std::array<float, 2> pushedLevel {};      // the gain last handed to the sounding voices
    };
}
