#pragma once

namespace dspcore
{
    /** The preview player (spec Amendment 15): one extra sample voice that is not a pad and has no host parameter.
        It plays the buffer in the store's preview slot once, from start to end, at the file's own pitch (the pad
        voice's Hermite SampleReader at fileRate / fs), at the file's own level, centre, with no filter, lo-fi or
        envelope. Start and stop use a 5 ms raised-cosine fade (Amendment 11); a new buffer in the slot fades the
        current one out first, an emptied slot fades it out and stops, and the last 5 ms of a sample fade out the same way
        (so one that does not end on silence does not click) before it stops.

        A graph source (no inputs, two outputs) joined to the master, so it sits before master volume and the
        limiter. The decoded buffer reaches this thread by the store's pointer exchange; the store frees the old
        one on the message thread. Audio thread: process() never allocates, locks or logs. */
    class PreviewPlayer final : public Device
    {
    public:
        static constexpr double fadeSeconds = PadVoice::releaseSeconds;   // the pad voice's 5 ms (Amendment 12)
        // Above the pads' play (0-31) and fade (32-47) slots: one names the buffer being read, one the latest
        // buffer seen in the slot (so a pointer compare cannot be fooled by a recycled address).
        static constexpr int playReader = 48, seenReader = 49;

        explicit PreviewPlayer (SampleStore& samples) : store (samples) {}

        void prepare (double sampleRate, int maxBlock) override;
        void reset() noexcept override;
        void process (juce::AudioBuffer<float>& audio, const juce::MidiBuffer&) noexcept DSPCORE_NONBLOCKING override;

        /** Any thread. True from the first block that starts a sample until it has ended or faded out. */
        bool busy() const noexcept { return isBusy.load(); }

    private:
        enum class State { idle, fadingIn, playing, fadingOut };

        void startSeen() noexcept DSPCORE_NONBLOCKING;
        void goIdle() noexcept DSPCORE_NONBLOCKING;

        SampleStore& store;
        SampleReader reader;
        const SampleBuffer* seen = nullptr;   // the slot's buffer as of the last block
        bool wantStart = false;               // `seen` is new and not yet started
        State state = State::idle;
        double fs = 48000.0;
        int fadeSamples = 240, ramp = 0;      // ramp 0..fadeSamples: the fade position, gain = raisedCosine (ramp / fadeSamples)
        std::atomic<bool> isBusy { false };
    };
}
