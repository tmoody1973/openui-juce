#include "../../apps/sixteen/SixteenProcessor.h"

#include <juce_events/juce_events.h>

// Row R2 through the product (Task 13 fix round 1): SixteenProcessor's getStateInformation and setStateInformation
// (apvts.replaceState, then Engine::restoreState), into a new instance restored before and after prepareToPlay.
namespace
{
    constexpr double stateTestFs = 48000.0;
    constexpr int stateTestBlock = 512, stateTestBlocks = 188;   // about 2 s
    constexpr int stateTestSettleBlocks = 19;                    // about 200 ms with no notes before the compared part

    const std::pair<const char*, float> stateTestParams[] = {
        { "seq_play", 1.0f }, { "seq_swing", 62.0f }, { "seq_tempo", 120.0f }, { "pad1_cutoff", 900.0f },
        { "pad3_pitch", -5.0f }, { "pad7_pan", -0.6f }, { "synth1_osc2_level", -12.0f }, { "synth1_osc2_detune", 9.0f },
        { "synth1_cutoff", 1800.0f }, { "synth1_attack", 60.0f }, { "master_volume", -3.0f }, { "pads_level", -2.0f }
    };

    void stateTestPump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    void stateTestSetParams (juce::AudioProcessor& p)
    {
        for (const auto& [id, value] : stateTestParams)
            for (auto* param : p.getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param); ranged != nullptr && ranged->getParameterID() == id)
                    ranged->setValueNotifyingHost (ranged->convertTo0to1 (value));
    }

    /** About 200 ms with no notes, then pads (notes 36, 38) and the synth (note 60); stereo out, interleaved. */
    std::vector<float> stateTestRender (juce::AudioProcessor& p)
    {
        std::vector<float> out;
        juce::AudioBuffer<float> buffer (2, stateTestBlock);

        for (int b = 0; b < stateTestSettleBlocks + stateTestBlocks; ++b)
        {
            juce::MidiBuffer midi;

            if (b == stateTestSettleBlocks)
            {
                midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 120), 0);
                midi.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 90), 100);
                midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 200);
            }

            buffer.clear();
            p.processBlock (buffer, midi);

            for (int i = 0; i < stateTestBlock; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    out.push_back (buffer.getSample (ch, i));
        }

        return out;
    }

    /** Max |a - b| over interleaved stereo samples [from, to). */
    float stateTestMaxDiff (const std::vector<float>& a, const std::vector<float>& b, size_t from, size_t to)
    {
        float worst = 0.0f;

        for (size_t i = from; i < to; ++i)
            worst = juce::jmax (worst, std::abs (a[i] - b[i]));

        return worst;
    }
}

class SixteenStateTests final : public juce::UnitTest
{
public:
    SixteenStateTests() : juce::UnitTest ("Sixteen state", "Sixteen") {}

    void runTest() override
    {
        testRoundTrip (false);
        testRoundTrip (true);
    }

private:
    void testRoundTrip (bool restoreAfterPrepare)
    {
        beginTest (juce::String ("R2 through SixteenProcessor: restore ") + (restoreAfterPrepare ? "after" : "before")
                   + " prepareToPlay, the same audio (<= -120 dBFS) and the same saved state");

        auto a = std::unique_ptr<juce::AudioProcessor> (createPluginFilter());
        stateTestSetParams (*a);
        juce::MemoryBlock saved;
        a->getStateInformation (saved);
        a->prepareToPlay (stateTestFs, stateTestBlock);

        auto b = std::unique_ptr<juce::AudioProcessor> (createPluginFilter());

        if (restoreAfterPrepare)
            b->prepareToPlay (stateTestFs, stateTestBlock);

        b->setStateInformation (saved.getData(), (int) saved.getSize());

        if (! restoreAfterPrepare)
            b->prepareToPlay (stateTestFs, stateTestBlock);

        stateTestPump (3000);   // the kit decodes on each instance's loader thread

        juce::MemoryBlock savedB;
        b->getStateInformation (savedB);
        expect (savedB == saved, "B saves what it restored");

        const auto outA = stateTestRender (*a);
        const auto outB = stateTestRender (*b);
        // The compared part starts with the notes. Before them, a restore into a prepared instance ramps each
        // parameter from its default with its smoothing (20 ms, the synth cutoff 20 + 50 ms): logged, not compared.
        const auto split = (size_t) (2 * stateTestSettleBlocks * stateTestBlock);
        const auto peak = stateTestMaxDiff (outA, std::vector<float> (outA.size(), 0.0f), split, outA.size());
        const auto settle = stateTestMaxDiff (outA, outB, 0, split);
        const auto diff = stateTestMaxDiff (outA, outB, split, outA.size());
        logMessage ("A peak " + juce::String (peak) + ", max |A - B| " + juce::String (diff)
                    + " (first 200 ms, no notes: " + juce::String (settle) + ")");
        expectGreaterThan (peak, 0.01f, "A makes sound");
        expectLessOrEqual (diff, 1.0e-6f, "R2: <= -120 dBFS");
    }
};

static SixteenStateTests sixteenStateTests;
