#pragma once

namespace dspcore
{
    /** One node of the rack: a source or an effect. process() works in place; effects read and
        write the buffer, sources write it. prepare() and reset() run off the audio thread's
        hot path (prepare allocates); process() never allocates, locks or logs. */
    class Device
    {
    public:
        virtual ~Device() = default;

        virtual void prepare (double sampleRate, int maxBlock) = 0;
        virtual void reset() noexcept = 0;
        virtual void process (juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi) noexcept DSPCORE_NONBLOCKING = 0;
        virtual int latencySamples() const noexcept { return 0; }
    };
}
