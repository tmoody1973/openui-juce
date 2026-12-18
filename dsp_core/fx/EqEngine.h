#pragma once

namespace dspcore
{
    /** Three-band EQ (spec 3.3.1): low shelf, mid bell, high shelf, each a `dsp::IIR::Filter` per channel with
        RBJ coefficients (juce_IIRFilter.h:92-118). Runs in double so a neutral EQ stays below -120 dBFS of
        error (E1) and low corners at 192 kHz keep their shape (E2). Coefficients are recomputed when the
        slot's smoothed values change: every sample while they glide, every 32 samples when still
        (spec Amendment 11). */
    class EqEngine final : public FxEngine
    {
    public:
        void prepare (const juce::dsp::ProcessSpec&) override;
        void reset() noexcept DSPCORE_NONBLOCKING override;
        void setParams (const std::array<float, numFxParams>& p01, double bpm) noexcept DSPCORE_NONBLOCKING override;
        void process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING override;

    private:
        static constexpr int numBands = 3, maxChannels = 2;
        using Coefficients = juce::dsp::IIR::Coefficients<double>;

        std::array<Coefficients::Ptr, numBands> coefficients;   // one set per band, shared by both channels
        std::array<std::array<juce::dsp::IIR::Filter<double>, numBands>, maxChannels> filters;
        std::array<float, numFxParams> last {};
        double fs = 48000.0;
        bool fresh = true;   // recompute on the next setParams, whatever the values
    };
}
