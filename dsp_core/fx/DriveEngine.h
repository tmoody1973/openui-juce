#pragma once

namespace dspcore
{
    /** Drive (spec 3.3.7): y = tanh(g x) x trim at 8x through `dsp::Oversampling` (3 stages, amendment 7,
        filterHalfBandPolyphaseIIR, maximum quality, integer latency on; juce_Oversampling.h:98-102), then an SVF
        low-pass for tone, off at 20 kHz. The oversampler and its buffers are built in prepare()
        (initProcessing sizes them, juce_Oversampling.h:132); process() only runs them. */
    class DriveEngine final : public FxEngine
    {
    public:
        void prepare (const juce::dsp::ProcessSpec&) override;
        void reset() noexcept DSPCORE_NONBLOCKING override;
        void setParams (const std::array<float, numFxParams>& p01, double bpm) noexcept DSPCORE_NONBLOCKING override;
        void process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING override;

        /** L_os: the oversampler's getLatencyInSamples() read at prepare, rounded (it is whole with integer latency on). */
        int latencySamples() const noexcept DSPCORE_NONBLOCKING override { return latency; }

        /** getLatencyInSamples() as JUCE returned it, before rounding (juce_Oversampling.h:123). */
        float oversamplingLatency() const noexcept { return rawLatency; }

        /** The mapped values setParams() last stored (tests check the p mappings, spec 3.3.7). */
        float driveGain() const noexcept { return drive; }
        float trimGain() const noexcept { return trim; }
        bool toneActive() const noexcept { return toneOn; }
        float toneCutoffHz() const noexcept { return toneHz; }

    private:
        void setTone (float hz) noexcept DSPCORE_NONBLOCKING;

        std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
        juce::dsp::StateVariableTPTFilter<float> tone;
        double fs = 48000.0;
        float drive = 1.0f, trim = 1.0f, toneHz = -1.0f, rawLatency = 0.0f;
        int latency = 0;
        bool toneOn = false;
    };
}
