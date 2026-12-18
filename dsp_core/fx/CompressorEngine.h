#pragma once

namespace dspcore
{
    /** Compressor (spec 3.3.2): `dsp::Compressor` (peak ballistics, hard knee; juce_Compressor.h:54-63,
        juce_Compressor.cpp:98-109), then make-up through `dsp::Gain` (juce_Gain.h:54). The setters only store
        values and recompute coefficients (juce_Compressor.cpp:120-129, juce_BallisticsFilter.cpp): no allocation. */
    class CompressorEngine final : public FxEngine
    {
    public:
        /** The make-up gain ramps over 32 samples between updates (every sample while p5 glides, every 32 when
            still; spec Amendment 11), so a p5 move has no steps
            (setRampDurationSeconds, juce_Gain.h:63-70, only re-snaps a SmoothedValue: juce_Gain.h:90-94,
            juce_SmoothedValue.h:268-281; no allocation). */
        void prepare (const juce::dsp::ProcessSpec& spec) override
        {
            compressor.prepare (spec);
            makeUp.prepare (spec);
            makeUp.setRampDurationSeconds (32.0 / spec.sampleRate);
            fresh = true;
        }

        void reset() noexcept DSPCORE_NONBLOCKING override
        {
            compressor.reset();   // fills the detector state (juce_BallisticsFilter.cpp, reset)
            makeUp.reset();
            fresh = true;
        }

        void setParams (const std::array<float, numFxParams>& p, double) noexcept DSPCORE_NONBLOCKING override
        {
            compressor.setThreshold (fxmap::linear (p[0], -60.0f, 0.0f));
            compressor.setRatio (fxmap::skewedMid (p[1], 1.0f, 20.0f, 4.0f));
            compressor.setAttack (fxmap::logarithmic (p[2], 0.1f, 100.0f));
            compressor.setRelease (fxmap::logarithmic (p[3], 10.0f, 1000.0f));
            makeUp.setGainDecibels (fxmap::linear (p[4], 0.0f, 24.0f));   // p6 unused

            if (fresh)
                makeUp.reset();   // after a reset the first make-up value applies at once (juce_Gain.h:90-94)

            fresh = false;
        }

        void process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING override
        {
            const juce::dsp::ProcessContextReplacing<float> context (block);
            compressor.process (context);
            makeUp.process (context);
        }

    private:
        juce::dsp::Compressor<float> compressor;
        juce::dsp::Gain<float> makeUp;
        bool fresh = true;
    };
}
