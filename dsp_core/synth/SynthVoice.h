#pragma once

namespace dspcore
{
    /** Per-voice modulation input (design 6.4). All neutral in Milestone 6; later groups write it and the
        voice code does not change. cutoffOffset and pan have no consumer yet (the filter and pan stages
        are not per voice). */
    struct VoiceMod { float pitchSemis = 0.0f, cutoffOffset = 0.0f, level = 1.0f, pan = 0.0f; };

    /** The per-voice filter slot after the oscillators. Empty (identity) in Milestone 6; the shared device
        filter stays its own graph node (spec 2.1, decision 8). */
    struct VoiceFilterSlot { float process (float in) noexcept DSPCORE_NONBLOCKING { return in; } };

    /** Everything a note-on reads, captured at the moment the note was played. */
    struct VoiceNote
    {
        int note = 69;
        std::array<BlepOsc::Wave, 2> wave { BlepOsc::Wave::saw, BlepOsc::Wave::saw };
        std::array<int, 2> octave { 0, 0 };
        std::array<float, 2> detuneCents { 0.0f, 0.0f };
        std::array<float, 2> level { 1.0f, 0.0f };      // linear gain
        double attackSeconds = 0.005, decaySeconds = 0.2;
        float sustain = 0.7f;
    };

    /** One synth voice: osc1 + osc2 x level, x 0.25 (-12 dB), our linear envelope (spec 3.2, amendment 3). */
    class SynthVoice
    {
    public:
        /** Room for osc1 and osc2 at unison 7, a sub and a noise source (design 6.4). The array is fixed, so
            turning the extras on later allocates nothing. Milestone 6 runs the first kRunningOsc. */
        static constexpr int kMaxOscPerVoice = 2 * 7 + 2;
        static constexpr int kRunningOsc = 2;
        static constexpr double stealFadeSeconds = 0.003;   // spec 3.2

        void prepare (double sampleRate) noexcept;

        /** Starts the note now, or, if the voice is still sounding, fades it out over 3 ms and then starts
            the note (a note-on never lands on a sounding voice, so the envelope never jumps to 0). */
        void startNote (const VoiceNote& n) noexcept DSPCORE_NONBLOCKING;
        void release (double seconds) noexcept DSPCORE_NONBLOCKING;
        void stop() noexcept DSPCORE_NONBLOCKING;

        void setDetune (int o, float cents) noexcept DSPCORE_NONBLOCKING;
        void setLevel (int o, float gain) noexcept DSPCORE_NONBLOCKING { level[(size_t) o] = gain; }
        void setMod (const VoiceMod& m) noexcept DSPCORE_NONBLOCKING;

        float process() noexcept DSPCORE_NONBLOCKING;

        bool active() const noexcept { return isActive; }
        bool fading() const noexcept { return isFading; }
        bool releasing() const noexcept { return envelope.releasing(); }
        int note() const noexcept { return current.note; }
        float envelopeLevel() const noexcept { return lastEnv; }

    private:
        void begin (const VoiceNote& n) noexcept DSPCORE_NONBLOCKING;
        void updateFrequency (int o) noexcept DSPCORE_NONBLOCKING;

        std::array<BlepOsc, kMaxOscPerVoice> osc;
        VoiceFilterSlot filterSlot;
        LinearEnvelope envelope;
        VoiceMod mod;
        VoiceNote current, pending;
        std::array<float, 2> detune {}, level {};
        double fs = 48000.0;
        int fadeSteps = 144, fadeCounter = 0;
        float lastEnv = 0.0f;
        bool isActive = false, isFading = false, hasPending = false;
    };
}
