#pragma once

namespace dspcore
{
    /** Chorus (spec 3.3.5): `dsp::Chorus` with its own mix fixed at 1 (linear rule, juce_Chorus.cpp:45, so
        1 is fully wet). Setters only store values and move smoothing targets (juce_Chorus.cpp:49-90, :133-141). */
    class ChorusEngine final : public FxEngine
    {
    public:
        void prepare (const juce::dsp::ProcessSpec& spec) override
        {
            chorus.prepare (spec);
            chorus.setMix (1.0f);
            chorus.reset();
            fresh = true;
        }

        void reset() noexcept DSPCORE_NONBLOCKING override
        {
            chorus.reset();
            fresh = true;
        }

        /** After a reset the first values apply at once: a second reset() snaps the class's depth and feedback
            smoothers to them (juce_Chorus.cpp:126-129). Its reset allocates nothing once prepared: the delay
            line, oscillator and mixer only clear (juce_DelayLine.cpp:102-110, juce_DryWetMixer.cpp:96-105, the
            mixer's buffer already at its power-of-two size). Depth 0 is then a fixed delay from the first
            sample (E10). */
        void setParams (const std::array<float, numFxParams>& p, double) noexcept DSPCORE_NONBLOCKING override
        {
            chorus.setRate (fxmap::logarithmic (p[0], 0.01f, 10.0f));
            chorus.setDepth (p[1]);
            chorus.setCentreDelay (fxmap::linear (p[2], 1.0f, 30.0f));
            chorus.setFeedback (fxmap::linear (p[3], -0.95f, 0.95f));   // p5, p6 unused

            if (fresh)
                chorus.reset();

            fresh = false;
        }

        void process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING override
        {
            chorus.process (juce::dsp::ProcessContextReplacing<float> (block));
        }

    private:
        juce::dsp::Chorus<float> chorus;
        bool fresh = true;
    };
}
