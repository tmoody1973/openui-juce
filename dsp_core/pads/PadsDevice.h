#pragma once

#include <atomic>
#include <cstdint>

namespace dspcore
{
    /** One pad: two playing voices plus one slot where a stolen voice fades out (spec 3.1). The
        smoothed values are shared by the pad's voices. */
    struct PadChannel
    {
        static constexpr int numPlaying = 2;

        std::array<PadVoice, numPlaying + 1> voices;
        std::array<int, numPlaying + 1> role { 0, 1, 2 };   // role[0..1] play, role[2] fades; values index `voices`

        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> level, cutoff;   // linear gain, Hz
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> pan, pitch, resonance, mute;
        float panL = 0.7071f, panR = 0.7071f;   // cached constant-power gains for the current pan
    };

    /** The 16 pads (spec 3.1): MIDI notes 36-51 on channels other than 2-4 play pads 1-16, one shot each.
        The step sequencer and note repeat (spec 3.4) run inside it, sample-accurate with the MIDI.
        Audio-thread entry points are process() and trigger(). */
    class PadsDevice final : public Device
    {
    public:
        PadsDevice (const PadsRefs& pads, const std::array<PadRefs, numPads>& pad, const SeqRefs& seqRefs, SampleStore& store);

        void prepare (double sampleRate, int maxBlock) override;
        void reset() noexcept override;
        void process (juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi) noexcept DSPCORE_NONBLOCKING override;

        /** Audio thread only (the standalone's clicks and keys arrive as MIDI). pad is 0-based. */
        void trigger (int pad, int velocity) noexcept DSPCORE_NONBLOCKING;

        /** How many times a pad voice has started on this pad (from any source); only ever grows. Any thread. */
        std::uint32_t hitCount (int pad) const noexcept
        {
            return pad >= 0 && pad < numPads ? hits[(size_t) pad].load (std::memory_order_relaxed) : 0u;
        }

        /** Choke hook (design 6.4): pads sharing a non-zero group release each other on note-on.
            All 0 in Milestone 6, so nothing is ever choked. */
        std::array<int, numPads> chokeGroup {};

        /** Patterns (message thread: setPattern), the host clock (audio thread, before each process():
            sequencer().clock().setHost) and currentBpm() (any thread). */
        Sequencer& sequencer() noexcept { return seq; }

        // Inspection, for tests.
        int numActive (int pad) const noexcept;                     // voices still sounding, fading ones included
        bool anyReleasing (int pad) const noexcept;
        const SampleBuffer* voiceBuffer (int pad, int playingSlot) const noexcept;

    private:
        void processChunk (juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi, int offset, int count) noexcept DSPCORE_NONBLOCKING;
        int renderUntil (juce::AudioBuffer<float>& audio, int from, int to, int offset) noexcept DSPCORE_NONBLOCKING;
        void renderRange (juce::AudioBuffer<float>& audio, int from, int to, int offset) noexcept DSPCORE_NONBLOCKING;
        void renderPad (int pad, juce::AudioBuffer<float>& audio, int from, int to, int offset) noexcept DSPCORE_NONBLOCKING;
        void handleMidi (const juce::MidiMessageMetadata& event) noexcept DSPCORE_NONBLOCKING;
        void setTargets (PadChannel&, const PadRefs&) noexcept DSPCORE_NONBLOCKING;
        void snapToParams (PadChannel&, const PadRefs&) noexcept DSPCORE_NONBLOCKING;
        int acquirePlayingSlot (int pad) noexcept DSPCORE_NONBLOCKING;
        void chokeOthers (int pad) noexcept DSPCORE_NONBLOCKING;
        bool channelActive (const PadChannel&) const noexcept DSPCORE_NONBLOCKING;
        void setPan (PadChannel&, float pan) const noexcept DSPCORE_NONBLOCKING;

        PadsRefs padsRefs;
        std::array<PadRefs, numPads> padRefs;
        SampleStore& store;
        Sequencer seq;
        std::array<PadChannel, numPads> channels;
        std::array<std::atomic<std::uint32_t>, numPads> hits {};   // trigger() on the audio thread; the editor reads

        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> padsLevel;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> lofiMix;
        std::vector<float> blockLevel, blockLofi;   // per-sample ramps for the chunk being rendered
        double fs = 48000.0;
        int blockCapacity = 0;
        uint64_t noteCounter = 0;
    };
}
