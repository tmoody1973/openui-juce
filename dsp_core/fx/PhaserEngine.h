#pragma once

namespace dspcore
{
    /** Phaser (spec 3.3.6): `dsp::Phaser`, six first-order all-pass stages (juce_Phaser.h:209), its own mix
        fixed at 1. Setters only store values and move smoothing targets (juce_Phaser.cpp:55-97, :146-154). */
    class PhaserEngine final : public FxEngine
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& spec) override
        {
            phaser.prepare (spec);
            phaser.setMix (1.0f);
            phaser.reset();
            fresh = true;
        }

        void reset() noexcept DSPCORE_NONBLOCKING override
        {
            phaser.reset();
            fresh = true;
        }

        /** After a reset the first values apply at once: a second reset() snaps the class's depth and feedback
            smoothers (juce_Phaser.cpp:137-140). Its reset allocates nothing once prepared (filters, oscillator
            and mixer only clear; juce_DryWetMixer.cpp:96-105). */
        void setParams (const std::array<float, numFxParams>& p, double) noexcept DSPCORE_NONBLOCKING override
        {
            phaser.setRate (fxmap::logarithmic (p[0], 0.01f, 10.0f));
            phaser.setDepth (p[1]);
            phaser.setCentreFrequency (fxmap::logarithmic (p[2], 100.0f, 5000.0f));
            phaser.setFeedback (fxmap::linear (p[3], -0.95f, 0.95f));   // p5, p6 unused

            if (fresh)
                phaser.reset();

            fresh = false;
        }

        void process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING override
        {
            phaser.process (juce::dsp::ProcessContextReplacing<float> (block));
        }

    private:
        juce::dsp::Phaser<float> phaser;
        bool fresh = true;
    };
}
