#include <dsp_core/dsp_core.h>

#include "AllocCounter.h"

#include <map>

// Spec 6: the engine's process path allocates and frees nothing, including inside AudioProcessorGraph
// (patches/juce/0001-graph-reuse-output-buffer.patch). Counted on the processing thread after the first prepare.
namespace
{
    using dspcore::DeviceId;
    using dspcore::Engine;

    constexpr double allocTestFs = 48000.0;

    /** The real factory files by library name (kit or loops): the preview player's reference signals. */
    Engine::FactorySound allocTestLookup (const juce::String& name)
    {
        static auto cache = [] { const juce::MemoryBlock warm; return std::map<juce::String, juce::MemoryBlock>(); }();   // leak counter first
        const auto loop = name.startsWith ("loop_");
        const auto dir = juce::File (__FILE__).getParentDirectory().getChildFile ("../../samples/factory").getChildFile (loop ? "loops" : "kit");
        auto found = cache.find (name);

        if (found == cache.end())
        {
            juce::MemoryBlock block;

            if (! dir.getChildFile (name + ".wav").loadFileAsData (block))
                return {};

            found = cache.emplace (name, std::move (block)).first;
        }

        return { found->second.getData(), found->second.getSize(), loop };
    }

    struct AllocRig
    {
        /** `channels` 1 is the effect target's mono layout (spec 1). */
        explicit AllocRig (bool effect = false, int channels = 2) : numChannels (channels)
        {
            juce::MessageManager::getInstance();   // this thread is the message thread
            refs = dspcore::addParameters (all);
            engine = std::make_unique<Engine> (refs, effect, allocTestLookup);
            const auto kit = juce::File (__FILE__).getParentDirectory().getChildFile ("../../samples/factory/kit");
            engine->loadFile (0, kit.getChildFile ("kick_deep.wav"));
            engine->loadFile (6, kit.getChildFile ("hat_closed.wav"));

            dspcore::Sequencer::Pattern steps {};
            for (size_t i = 0; i < 16; i += 2)
                steps[i] = 100;

            engine->sequencer().setPattern (6, steps);
            refs.seq.play->setValueNotifyingHost (1.0f);
            engine->prepare (allocTestFs, 512);
            host.setSize (numChannels, 4096);
            midi.ensureSize (4096);
        }

        /** One host block of n samples with notes for the pads, synth 1 and synth 2; heap events inside process. */
        alloccounter::Counts block (int n)
        {
            host.clear();
            juce::AudioBuffer<float> audio (host.getArrayOfWritePointers(), numChannels, 0, n);   // refers: no allocation

            for (int ch = 0; ch < numChannels; ++ch)   // an effect input: a ramp the engine has to carry
                for (int i = 0; i < n; ++i)
                    audio.setSample (ch, i, 0.25f * (float) ((i % 64) - 32) / 32.0f);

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
                if (rewireBetween)   // the processor's timer: message thread, outside the counted process()
                    engine->rebuildConnections();

                const auto c = block (n);
                total.allocs += c.allocs;
                total.frees += c.frees;
            }

            return total;
        }

        /** `blocks` blocks of 256 samples, 32 notes posted before each (pads, synth channel 1, note-offs). */
        alloccounter::Counts runPosted (int blocks, int notesPerBlock)
        {
            alloccounter::Counts total;

            for (int b = 0; b < blocks; ++b)
            {
                for (int i = 0; i < notesPerBlock; ++i)
                    engine->postNote (36 + (i % 40), i % 3 == 0 ? 0 : 100);

                const auto c = block (256);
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
        bool rewireBetween = false;
        const int numChannels;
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

        expectNone ("(j) 32 posted notes between blocks, 100 blocks", rig.runPosted (100, 32));

        // Task 3b: each started voice bumps a per-pad atomic; the sequencer, the MIDI notes and the posted notes all count.
        AllocRig counting;
        const auto hitsBefore = counting.engine->padHitCount (0) + counting.engine->padHitCount (6);
        expectNone ("(n) hit counting: 100 blocks with sequencer steps, MIDI and posted notes", counting.runPosted (100, 8));
        expect (counting.engine->padHitCount (0) + counting.engine->padHitCount (6) > hitsBefore, "the counts grew while nothing allocated");

        // Rack level 2 (entry criterion 3): all eight kinds routed in a chain after synth 2, signal flowing, then
        // every kind of switch while the audio runs (fades, the master dip, the graph's render-sequence swap).
        AllocRig routed;
        routed.rewireBetween = true;
        routed.engine->setActive (DeviceId::synth2, true);

        for (int n = 0; n < dspcore::numFx; ++n)
        {
            routed.refs.fx[(size_t) n].type->setValueNotifyingHost (routed.refs.fx[(size_t) n].type->convertTo0to1 ((float) n));
            routed.engine->setActive (dspcore::fxId (n), true);
        }

        routed.engine->prepare (allocTestFs, 512);
        expect (routed.engine->routingDiagnostics().isEmpty(), routed.engine->routingDiagnostics().joinIntoString (" | "));
        expectNone ("(o) eight effects, one of each kind, chained after synth 2: 400 random blocks", routed.run (allocRandomSizes (400, 95)));
        dspcore::MasterDevice master (routed.refs.master);
        master.prepare (allocTestFs, 512);
        expectGreaterThan (routed.engine->latencySamples(), master.latencySamples(),
                           "the chain is in the signal path: its Drive and Limiter latencies add to L_lim");
        routed.refs.rack.fxPosition[2]->setValueNotifyingHost (0.0f);   // Fx 3 to the top: a move, so the master dips
        expectNone ("(p) a move: master dip, rewiring, fade-in; 100 random blocks", routed.run (allocRandomSizes (100, 96)));
        routed.refs.fx[4].input->setValueNotifyingHost (routed.refs.fx[4].input->convertTo0to1 (1.0f));   // Fx 5 takes the pads
        expectNone ("(q) an input change: 100 random blocks", routed.run (allocRandomSizes (100, 97)));
        routed.engine->setActive (dspcore::fxId (1), false);
        expectNone ("(r) Fx 2 removed: fade-out, dip, disconnect; 100 random blocks", routed.run (allocRandomSizes (100, 98)));
        routed.engine->setActive (DeviceId::synth3, true);
        routed.refs.rack.padsBypass->setValueNotifyingHost (1.0f);
        expectNone ("(s) synth 3 added (fade-in) and the pads bypassed (fade-out): 100 random blocks", routed.run (allocRandomSizes (100, 99)));

        AllocRig mono (true, 1);   // spec 1: the effect target's mono in and out (stereo scratch from prepare)
        expectNone ("(h) effect target, mono: 400 blocks of random size 1..512", mono.run (allocRandomSizes (400, 90)));
        expectNone ("(i) effect target, mono: ten 4096-sample host blocks into an engine prepared for 512",
                    mono.run (std::vector<int> (10, 4096)));

        // Amendment 15: the preview player. The decode and the pointer exchange happen on this (loader) thread
        // outside the counted blocks; process() only reads the published buffer.
        AllocRig preview;
        expect (preview.engine->audition ("kick_deep"));
        expectNone ("(k) auditioning: fade-in, playing, 100 random blocks", preview.run (allocRandomSizes (100, 91)));
        expect (preview.engine->audition ("loop_swung_90"));
        expectNone ("(l) a new sample fades the current one out and starts: 100 random blocks", preview.run (allocRandomSizes (100, 92)));
        preview.engine->stopAudition();
        expectNone ("(m) stopAudition: fade-out, then idle: 100 random blocks", preview.run (allocRandomSizes (100, 93)));

        expect (preview.engine->audition ("hat_closed"));
        expectNone ("(n) a short sample plays through its final 5 ms fade-out to the end: 100 random blocks", preview.run (allocRandomSizes (100, 94)));
        expect (! preview.engine->isAuditioning());

        // Parked 3b: FxSlot::reset() -> initialiseState() -> DryWetMixer::reset(), which resizes its buffer
        // (juce_DryWetMixer.cpp:96-104). After prepare() the size is already right, so nothing is allocated.
        // reset() runs on the message thread only (Device::reset; DeviceNode does not forward AudioProcessor::reset),
        // so it carries no DSPCORE_NONBLOCKING; this checks it would be safe anyway.
        dspcore::FxSlot slot (rig.refs.fx[0]);
        slot.prepare (allocTestFs, 512);
        alloccounter::begin();
        slot.reset();
        const auto slotCount = alloccounter::end();   // read before the message String is built
        expectNone ("(f) FxSlot::reset() after prepare()", slotCount);

        // FxEngine::reset() is on the audio path: FxSlot::switchType resets the incoming engine (FxSlot.cpp:133).
        const std::array<float, dspcore::numFxParams> params { 0.3f, 0.6f, 0.2f, 0.8f, 0.5f, 0.4f };

        for (const auto& row : dspcore::fxKindTable)
        {
            auto engine = row.make();
            engine->prepare ({ allocTestFs, 512, 2 });
            alloccounter::begin();
            engine->reset();
            engine->setParams (params, 120.0);   // a fresh engine applies at once: Reverb prepare()s again here
            const auto engineCount = alloccounter::end();
            expectNone ("(g) " + juce::String (row.name) + " engine reset() + setParams() after prepare()", engineCount);
        }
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
