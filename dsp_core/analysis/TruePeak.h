#pragma once

namespace dspcore
{
    /** True peak (spec 3.6): `dsp::Oversampling` with `filterHalfBandFIREquiripple`, 4x at 44.1/48 kHz, 2x at
        88.2/96, 1x at 176.4/192 (juce_Oversampling.h:68, :98-102; factor 0 is a copy, juce_Oversampling.cpp:556-559).
        Latency does not matter on this path. Stereo; the oversampler is built and sized in prepare(). */
    class TruePeak
    {
    public:
        /** Oversampling stages: 2 (4x) below 88.2 kHz, 1 (2x) below 176.4 kHz, else 0 (1x). */
        static int stagesFor (double sampleRate) noexcept;

        void prepare (double sampleRate, int maxBlock);
        void reset() noexcept DSPCORE_NONBLOCKING;

        /** Largest |x| of the oversampled signal over `block` (at most maxBlock samples, 1 or 2 channels). */
        float process (const juce::dsp::AudioBlock<const float>& block) noexcept DSPCORE_NONBLOCKING;

    private:
        std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    };
}
