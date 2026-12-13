#include <dsp_core/dsp_core.h>

#include "AllocCounter.h"

// Spec 6: the engine's process path allocates and frees nothing, including inside AudioProcessorGraph
// (patches/juce/0001-graph-reuse-output-buffer.patch). Counted on the processing thread after the first prepare.
namespace
{
    using dspcore::DeviceId;
    using dspcore::Engine;

    constexpr double allocTestFs = 48000.0;

    struct AllocRig
    {
        AllocRig()
        {
            juce::MessageManager::getInstance();   // this thread is the message thread
            refs = dspcore::addParameters (all);
            engine = std::make_unique<Engine> (refs, false);
            const auto kit = juce::File (__FILE__).getParentDirectory().getChildFile ("../../samples/factory/kit");
            engine->loadFile (0, kit.getChildFile ("kick_deep.wav"));
            engine->loadFile (6, kit.getChildFile ("hat_closed.wav"));

            dspcore::Sequencer::Pattern steps {};
            for (size_t i = 0; i < 16; i += 2)
                steps[i] = 100;

            engine->sequencer().setPattern (6, steps);
            refs.seq.play->setValueNotifyingHost (1.0f);
            engine->prepare (allocTestFs, 512);
            host.setSize (2, 4096);
            midi.ensureSize (4096);
        }

        /** One host block of n samples with notes for the pads, synth 1 and synth 2; heap events inside process. */
        alloccounter::Counts block (int n)
        {
            host.clear();
            juce::AudioBuffer<float> audio (host.getArrayOfWritePointers(), 2, 0, n);   // refers: no allocation
            midi.clear();
            midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0);
            midi.addEvent (juce::MidiMessage::noteOn (1, 60 + (count++ % 12), (juce::uint8) 90), n / 2);
            midi.addEvent (juce::MidiMessage::noteOn (3, 48, (juce::uint8) 90), n - 1);

            alloccounter::begin();
            engine->process (audio, midi, nullptr);
            return alloccounter::end();
        }

        /** Totals over blocks of the given sizes. */
        alloccounter::Counts run (const std::vector<int>& sizes)
        {
            alloccounter::Counts total;

            for (auto n : sizes)
            {
                const auto c = block (n);
                total.allocs += c.allocs;
                total.frees += c.frees;
            }

            return total;
        }

        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        dspcore::ParamRefs refs;
        std::unique_ptr<Engine> engine;
        juce::AudioBuffer<float> host;
        juce::MidiBuffer midi;
        int count = 0;
    };

    std::vector<int> allocRandomSizes (int howMany, juce::int64 seed)
    {
        juce::Random r (seed);
        std::vector<int> sizes;

        for (int i = 0; i < howMany; ++i)
            sizes.push_back (1 + r.nextInt (512));

        return sizes;
    }
}

class EngineAllocTests final : public juce::UnitTest
{
public:
    EngineAllocTests() : juce::UnitTest ("Engine allocations", "dsp_rt") {}

    void runTest() override
    {
        beginTest ("the counter sees a malloc and a free on the flagged thread");
        alloccounter::begin();
        { std::unique_ptr<int> p (new int (1)); }
        const auto control = alloccounter::end();
        expect (control.allocs >= 1 && control.frees >= 1, "control");

        AllocRig rig;
        expectNone ("(a) 400 blocks of random size 1..512", rig.run (allocRandomSizes (400, 12)));

        rig.engine->setActive (DeviceId::synth2, true);   // message thread: rebuilds the graph
        expectNone ("(b) synth 2 activated, then 100 random blocks", rig.run (allocRandomSizes (100, 34)));

        rig.engine->restoreState (rig.engine->saveState());
        expectNone ("(c) restoreState, then 100 random blocks", rig.run (allocRandomSizes (100, 56)));

        expectNone ("(d) ten 4096-sample host blocks into an engine prepared for 512", rig.run (std::vector<int> (10, 4096)));
        expectNone ("(e) random again after the big blocks", rig.run (allocRandomSizes (100, 78)));
    }

private:
    void expectNone (const juce::String& what, alloccounter::Counts c)
    {
        beginTest (what);
        logMessage (what + ": allocs " + juce::String (c.allocs) + ", frees " + juce::String (c.frees));
        expectEquals (c.allocs, 0, "allocations");
        expectEquals (c.frees, 0, "frees");
    }
};

static EngineAllocTests engineAllocTests;
