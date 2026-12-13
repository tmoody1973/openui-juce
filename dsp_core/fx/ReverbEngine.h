#pragma once

namespace dspcore
{
    /** Reverb (spec 3.3.4): `dsp::Reverb` with wet 1 and dry 0 (juce_Reverb.h:64-69); the slot's mixer
        does the blend. setParameters only moves smoothing targets (juce_Reverb.h:81-94). */
    class ReverbEngine final : public FxEngine
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& s) override
        {
            spec = s;
            reverb.prepare (spec);
            fresh = true;
        }

        void reset() noexcept override
        {
            reverb.reset();   // clears the comb and all-pass buffers (juce_Reverb.h:130-140)
            fresh = true;
        }

        /** After a reset the first values apply at once, not over the class's own 10 ms glide: prepare() again
            at the same rate re-snaps its smoothers (juce_Reverb.h:121-126) and reallocates nothing, since every
            buffer already has its size (juce_Reverb.h:239-244). This is what makes width 0 exactly mono (E8). */
        void setParams (const std::array<float, numFxParams>& p, double) noexcept DSPCORE_NONBLOCKING override
        {
            juce::dsp::Reverb::Parameters r;
            r.roomSize = p[0];
            r.damping = p[1];
            r.width = p[2];
            r.freezeMode = p[3];   // the class freezes at >= 0.5 (juce_Reverb.h:210), as the spec says; p5, p6 unused
            r.wetLevel = 1.0f;
            r.dryLevel = 0.0f;
            reverb.setParameters (r);

            if (fresh)
                reverb.prepare (spec);

            fresh = false;
        }

        void process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING override
        {
            reverb.process (juce::dsp::ProcessContextReplacing<float> (block));
        }

    private:
        juce::dsp::Reverb reverb;
        juce::dsp::ProcessSpec spec {};
        bool fresh = true;
    };
}
