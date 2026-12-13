#pragma once

namespace dspcore
{
    /** What a type with no engine does: the audio comes out as it went in, latency 0. */
    class PassThrough final : public FxEngine
    {
    public:
        void prepare (const juce::dsp::ProcessSpec&) override {}
        void reset() noexcept override {}
        void setParams (const std::array<float, numFxParams>&, double) noexcept DSPCORE_NONBLOCKING override {}
        void process (juce::dsp::AudioBlock<float>) noexcept DSPCORE_NONBLOCKING override {}
    };
}
