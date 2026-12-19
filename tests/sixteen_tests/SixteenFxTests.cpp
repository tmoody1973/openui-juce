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
        testLatencyReportedAfterRebuild();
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

    void testLatencyReportedAfterRebuild()
    {
        beginTest ("latency re-reported after rebuild: a Drive slot placed after synth 1 adds L_os to the reported L_lim");
        SixteenProcessor p;
        p.prepareToPlay (fxTestFs, fxTestBlock);
        const auto lLim = p.getLatencySamples();

        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        const auto refs = dspcore::addParameters (all);
        refs.fx[0].type->setValueNotifyingHost (refs.fx[0].type->convertTo0to1 (6.0f));   // Drive (FxKind.h)
        dspcore::FxSlot drive (refs.fx[0]);
        drive.prepare (fxTestFs, fxTestBlock);

        expect (p.setDeviceEffectType (1, "Drive"));
        p.setDeviceActive ("effect", 1, true);   // after the last active device; Auto takes synth 1
        juce::AudioBuffer<float> audio (2, fxTestBlock);

        // No message loop, so the processor's 30 Hz timer never runs: each rebuild is driven here, and the reported
        // latency must already be the engine's when the call returns (spec 2.4: re-reported after each rebuild).
        int lagging = 0;

        for (int b = 0; b < 100; ++b)
        {
            audio.clear();
            juce::MidiBuffer none;
            p.processBlock (audio, none);
            p.getEngine().rebuildConnections();
            lagging += p.getLatencySamples() != p.getEngine().latencySamples() ? 1 : 0;
        }

        expectEquals (lagging, 0, "rebuild calls after which the reported latency was not yet the engine's");

        logMessage ("L_lim " + juce::String (lLim) + ", L_os " + juce::String (drive.latencySamples()) + ", reported " + juce::String (p.getLatencySamples()));
        expectGreaterThan (drive.latencySamples(), 0);
        expectEquals (p.getLatencySamples(), lLim + drive.latencySamples());
    }
};

static SixteenFxTests sixteenFxTests;
