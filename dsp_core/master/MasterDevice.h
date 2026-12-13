#pragma once

namespace dspcore
{
    /** Master (spec 3.5): gain (master_volume, 20 ms multiplicative smoothing) -> lookahead limiter.
        Always the last node; latency is L_lim whether the limiter is on or off. */
    class MasterDevice : public Device
    {
    public:
        explicit MasterDevice (const MasterRefs& r) : refs (r) {}

        void prepare (double sampleRate, int maxBlock) override;
        void reset() noexcept override;
        void process (juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi) noexcept DSPCORE_NONBLOCKING override;
        int latencySamples() const noexcept override { return limiter.latencySamples(); }

    private:
        float targetGain() const noexcept DSPCORE_NONBLOCKING;

        MasterRefs refs;
        LookaheadLimiter limiter;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> volume;
    };
}
