#pragma once

namespace dspcore
{
    /** Limiter (spec 3.3.8): stock `dsp::Limiter`, as-is (juce_Limiter.h:45-109): a -10 dB 4:1 compressor, a
        1000:1 compressor at the threshold, make-up of (3.75 - threshold) dB, a hard clip at +-1
        (juce_Limiter.cpp:80-98, h:85-97). The setters recompute coefficients and a smoothed make-up target
        (juce_Limiter.cpp:40-51, :80-98): no allocation, so they may run on the audio thread. */
    class LimiterEngine final : public FxEngine
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& spec) override
        {
            limiter.prepare (spec);   // juce_Limiter.cpp:55
            threshold = release = -1.0f;
        }

        void reset() noexcept DSPCORE_NONBLOCKING override
        {
            limiter.reset();   // compressor state and make-up snap (juce_Limiter.cpp:70-76)
        }

        void setParams (const std::array<float, numFxParams>& p, double) noexcept DSPCORE_NONBLOCKING override
        {
            const auto t = fxmap::linear (p[0], -24.0f, 0.0f);
            const auto r = fxmap::logarithmic (p[1], 1.0f, 1000.0f);   // p3-p6 unused

            if (! juce::exactlyEqual (t, threshold))
                limiter.setThreshold (threshold = t);   // juce_Limiter.h:54

            if (! juce::exactlyEqual (r, release))
                limiter.setRelease (release = r);       // juce_Limiter.h:57
        }

        void process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING override
        {
            limiter.process (juce::dsp::ProcessContextReplacing<float> (block));   // juce_Limiter.h:69
        }

        /** The mapped values setParams() last passed on (tests check the p mappings, spec 3.3.8). */
        float thresholdDb() const noexcept { return threshold; }
        float releaseMs() const noexcept { return release; }

    private:
        juce::dsp::Limiter<float> limiter;
        float threshold = -1.0f, release = -1.0f;
    };
}
