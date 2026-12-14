#include "../../apps/sixteen/SixteenProcessor.h"

#include <juce_events/juce_events.h>

// Spec 1, effect target "Sixteen FX": stereo in and stereo out, or mono in and mono out. Mono input feeds both
// channels; mono output is (L+R)/2. Built from the plugin's sources as the effect (JucePlugin_IsSynth=0).
namespace
{
    constexpr double fxTestFs = 48000.0;
    constexpr int fxTestBlock = 512, fxTestTotal = 48000;

    juce::AudioProcessor::BusesLayout fxTestLayout (juce::AudioChannelSet in, juce::AudioChannelSet out)
    {
        juce::AudioProcessor::BusesLayout l;

        if (! in.isDisabled())
            l.inputBuses.add (in);

        l.outputBuses.add (out);
        return l;
    }

    float fxTestInput (int i)
    {
        return 0.3f * std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * (float) i / (float) fxTestFs);
    }
}

class SixteenFxTests final : public juce::UnitTest
{
public:
    SixteenFxTests() : juce::UnitTest ("Sixteen FX", "Sixteen") {}

    void runTest() override
    {
        testLayouts();
        testMonoThroughTheProcessor();
    }

private:
    void testLayouts()
    {
        beginTest ("effect layouts (spec 1): stereo/stereo and mono/mono accepted; mixed layouts and no input refused");
        auto p = std::unique_ptr<juce::AudioProcessor> (createPluginFilter());
        const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();

        expect (p->checkBusesLayoutSupported (fxTestLayout (stereo, stereo)), "stereo in, stereo out");
        expect (p->checkBusesLayoutSupported (fxTestLayout (mono, mono)), "mono in, mono out");
        expect (! p->checkBusesLayoutSupported (fxTestLayout (mono, stereo)), "mono in, stereo out refused");
        expect (! p->checkBusesLayoutSupported (fxTestLayout (stereo, mono)), "stereo in, mono out refused");
        expect (! p->checkBusesLayoutSupported (fxTestLayout ({}, stereo)), "no input refused");
    }

    void testMonoThroughTheProcessor()
    {
        beginTest ("mono/mono through SixteenProcessor equals (L+R)/2 of the stereo render of the same signal (<= 1e-6, X1)");
        auto stereo = std::unique_ptr<juce::AudioProcessor> (createPluginFilter());
        auto mono = std::unique_ptr<juce::AudioProcessor> (createPluginFilter());
        expect (mono->setBusesLayout (fxTestLayout (juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono())), "mono layout set");
        expectEquals (mono->getTotalNumInputChannels(), 1);
        expectEquals (mono->getTotalNumOutputChannels(), 1);

        stereo->prepareToPlay (fxTestFs, fxTestBlock);
        mono->prepareToPlay (fxTestFs, fxTestBlock);
        juce::AudioBuffer<float> two (2, fxTestBlock), one (1, fxTestBlock);
        float worst = 0.0f, peak = 0.0f;

        for (int pos = 0; pos < fxTestTotal; pos += fxTestBlock)
        {
            for (int i = 0; i < fxTestBlock; ++i)
            {
                const auto x = fxTestInput (pos + i);
                two.setSample (0, i, x);
                two.setSample (1, i, x);
                one.setSample (0, i, x);
            }

            juce::MidiBuffer none;
            stereo->processBlock (two, none);
            mono->processBlock (one, none);

            for (int i = 0; i < fxTestBlock; ++i)
            {
                const auto expected = 0.5f * (two.getSample (0, i) + two.getSample (1, i));
                worst = juce::jmax (worst, std::abs (one.getSample (0, i) - expected));
                peak = juce::jmax (peak, std::abs (expected));
            }
        }

        logMessage ("mono vs (L+R)/2: max |diff| " + juce::String (worst) + ", stereo peak " + juce::String (peak));
        expectGreaterThan (peak, 0.1f, "the input reaches the output");
        expectLessOrEqual (worst, 1.0e-6f, "mono = (L+R)/2");
    }
};

static SixteenFxTests sixteenFxTests;
