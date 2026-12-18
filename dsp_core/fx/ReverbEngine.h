#pragma once

namespace dspcore
{
    /** Reverb (spec 3.3.4): `dsp::Reverb` with wet 1 and dry 0 (juce_Reverb.h:64-69); the slot's mixer
        does the blend. setParameters only moves smoothing targets (juce_Reverb.h:81-94).

        Freeze: the class cuts its input gain from 0.015 to 0 in one sample when freeze engages and back when it
        ends (juce_Reverb.h:91, not smoothed), and a frozen tank keeps that step forever. So the input is faded
        here first: freeze on fades the input to 0 over 20 ms (raised cosine) and only then freezes the class;
        freeze off unfreezes the class while the input is still at 0 and then fades the input back in. */
    class ReverbEngine final : public FxEngine
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& s) override
        {
            spec = s;
            reverb.prepare (spec);
            fadeSamples = juce::jmax (1, (int) std::lround (freezeFadeSeconds * spec.sampleRate));
            fresh = true;
        }

        void reset() noexcept DSPCORE_NONBLOCKING override
        {
            reverb.reset();   // clears the comb and all-pass buffers (juce_Reverb.h:130-140)
            fresh = true;
        }

        /** After a reset the first values apply at once, not over the class's own 10 ms glide: prepare() again
            at the same rate re-snaps its smoothers (juce_Reverb.h:121-126) and reallocates nothing, since every
            buffer already has its size (juce_Reverb.h:239-244). This is what makes width 0 exactly mono (E8). */
        void setParams (const std::array<float, numFxParams>& p, double) noexcept DSPCORE_NONBLOCKING override
        {
            last = p;
            wantFreeze = p[3] >= 0.5f;   // the class's own threshold (juce_Reverb.h:210), as the spec says; p5, p6 unused

            if (fresh)
            {
                frozen = wantFreeze;
                inputPos = wantFreeze ? 0 : fadeSamples;
            }

            apply();

            if (fresh)
                reverb.prepare (spec);

            fresh = false;
        }

        void process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING override
        {
            if (frozen && ! wantFreeze)
            {
                frozen = false;   // the input is at 0 here, so the class's gain step multiplies silence
                apply();
            }

            fadeInput (block);
            reverb.process (juce::dsp::ProcessContextReplacing<float> (block));

            if (wantFreeze && ! frozen && inputPos == 0)
            {
                frozen = true;
                apply();
            }
        }

    private:
        static constexpr double freezeFadeSeconds = 0.020;

        void apply() noexcept DSPCORE_NONBLOCKING
        {
            juce::dsp::Reverb::Parameters r;
            r.roomSize = last[0];
            r.damping = last[1];
            r.width = last[2];
            r.freezeMode = frozen ? 1.0f : 0.0f;
            r.wetLevel = 1.0f;
            r.dryLevel = 0.0f;
            reverb.setParameters (r);
        }

        /** inputPos counts 0 (input silent) ... fadeSamples (input whole), one step per sample towards the target. */
        void fadeInput (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING
        {
            const auto target = wantFreeze ? 0 : fadeSamples;

            if (inputPos == target && inputPos == fadeSamples)
                return;

            for (size_t i = 0; i < block.getNumSamples(); ++i)
            {
                inputPos += inputPos < target ? 1 : (inputPos > target ? -1 : 0);
                const auto g = raisedCosine ((float) inputPos / (float) fadeSamples);

                for (size_t ch = 0; ch < block.getNumChannels(); ++ch)
                    block.getChannelPointer (ch)[i] *= g;
            }
        }

        juce::dsp::Reverb reverb;
        juce::dsp::ProcessSpec spec {};
        std::array<float, numFxParams> last {};
        int fadeSamples = 960, inputPos = 960;
        bool fresh = true, wantFreeze = false, frozen = false;
    };
}
