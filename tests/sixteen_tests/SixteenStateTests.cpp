#include "../../apps/sixteen/SixteenProcessor.h"

#include <SixteenKitData.h>
#include <juce_events/juce_events.h>

#include <atomic>
#include <thread>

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
        testInstrumentLayouts();
        testRestoreOffMessageThread();
        testAnalysisDrainsWithNoEditor();
        testPadsCapReachesStore();
        testEverySampleAuditions();
        testDrainSkipsWhileWritersHoldLock();
        testRemovedSetRoundTrips();
    }

private:
    /** Task 12, Review Focus 5: the devices taken off by a header's remove key are saved, so a reopened project keeps them off;
        a save from before the removed set existed loads with nothing removed. */
    void testRemovedSetRoundTrips()
    {
        beginTest ("the removed set round-trips through saved state; an older save loads with nothing removed");
        SixteenProcessor saved;
        saved.setDeviceActive ("synth", 2, true);
        saved.setDeviceActive ("effect", 4, true);
        expect (saved.removeDevice ("effect", 4) && saved.removeDevice ("synth", 2), "both removed");
        expect (! saved.removeDevice ("synth", 3), "an inactive device cannot be removed");
        juce::MemoryBlock state;
        saved.getStateInformation (state);

        SixteenProcessor reopened;
        reopened.setStateInformation (state.getData(), (int) state.getSize());
        expect (reopened.isDeviceRemoved ("synth", 2) && reopened.isDeviceRemoved ("effect", 4), "still removed");
        expect (! reopened.isDeviceRemoved ("synth", 1) && ! reopened.isDeviceRemoved ("pads", 1), "nothing else is");
        expect (! reopened.getEngine().isActive (dspcore::synthId (1)) && ! reopened.getEngine().isActive (dspcore::fxId (3)), "and off");

        auto tree = juce::ValueTree::readFromData (state.getData(), state.getSize());
        tree.getChildWithName (dspcore::savedstate::panel).removeProperty ("removed", nullptr);
        juce::MemoryBlock older;
        { juce::MemoryOutputStream out (older, false); tree.writeToStream (out); }
        SixteenProcessor fromOlder;
        fromOlder.setStateInformation (older.getData(), (int) older.getSize());
        expect (! fromOlder.isDeviceRemoved ("synth", 2) && ! fromOlder.isDeviceRemoved ("effect", 4), "an older save has no removed devices");
        expectEquals (fromOlder.devicePosition ("synth", 1), 2, "and loads as before");
    }

    /** 3 s of held synth note 60 plus a pad hit every 24 blocks; drain (or not) after every block, no editor.
        The instrument clears its input, so the plumbing check uses the engine's own sound, not an injected sine. */
    static dspcore::AnalysisReadout stateTestPlayAndDrain (SixteenProcessor& p, bool drain)
    {
        p.prepareToPlay (stateTestFs, stateTestBlock);
        juce::AudioBuffer<float> buffer (2, stateTestBlock);

        for (int b = 0; b < 3 * (int) stateTestFs / stateTestBlock; ++b)
        {
            juce::MidiBuffer midi;

            if (b == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 110), 0);

            if (b % 24 == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 120), 10);

            buffer.clear();
            p.processBlock (buffer, midi);

            if (drain)
                p.drainAnalysisForTesting();
        }

        return p.latestReadout();
    }

    void testAnalysisDrainsWithNoEditor()
    {
        beginTest ("analysis drains with no editor");

        auto drained = std::unique_ptr<SixteenProcessor> (dynamic_cast<SixteenProcessor*> (createPluginFilter()));
        const auto a = stateTestPlayAndDrain (*drained, true);
        expect (std::isfinite (a.integrated) && a.integrated > -70.0, "integrated advanced: " + juce::String (a.integrated));

        auto silent = std::unique_ptr<SixteenProcessor> (dynamic_cast<SixteenProcessor*> (createPluginFilter()));
        const auto b = stateTestPlayAndDrain (*silent, false);
        expect (std::isinf (b.integrated) && b.integrated < 0.0, "no drain, no integrated value: " + juce::String (b.integrated));
    }

    void testDrainSkipsWhileWritersHoldLock()
    {
        beginTest ("analysis drain never blocks or reads while another thread holds the engine writer lock (a re-prepare)");

        auto p = std::unique_ptr<SixteenProcessor> (dynamic_cast<SixteenProcessor*> (createPluginFilter()));
        const auto before = stateTestPlayAndDrain (*p, false);   // audio went through the tap, nothing drained yet
        expect (std::isinf (before.integrated), "nothing drained yet");

        juce::WaitableEvent held, release;
        std::thread writer ([&]
        {
            const juce::ScopedLock lock (p->getEngine().writerLock());
            held.signal();
            release.wait (10000);
        });

        expect (held.wait (5000), "the writer thread holds the lock");
        p->drainAnalysisForTesting();   // must return at once and not read
        expect (std::isinf (p->latestReadout().integrated), "drain skipped while the lock is held");
        release.signal();
        writer.join();

        p->drainAnalysisForTesting();
        expect (std::isfinite (p->latestReadout().integrated), "drain advances once the lock is free");
    }

    void testPadsCapReachesStore()
    {
        beginTest ("pads_cap reaches the sample store");

        auto p = std::unique_ptr<SixteenProcessor> (dynamic_cast<SixteenProcessor*> (createPluginFilter()));
        auto* cap = dynamic_cast<juce::RangedAudioParameter*> (p->parameters().getParameter ("pads_cap"));
        expect (cap != nullptr, "pads_cap exists");

        if (cap == nullptr)
            return;

        expect (! p->getEngine().samples().isCapEnabled(), "off by default");
        cap->setValueNotifyingHost (1.0f);
        stateTestPump (200);
        expect (p->getEngine().samples().isCapEnabled(), "on after the switch");
        cap->setValueNotifyingHost (0.0f);
        stateTestPump (200);
        expect (! p->getEngine().samples().isCapEnabled(), "off again");
    }

    /** Amendment 15 through the product: every sound list_samples reports, loops included, auditions from the embedded
        resources; a loop is still refused on a pad. */
    void testEverySampleAuditions()
    {
        beginTest ("the embedded library: every manifest sound auditions, loops included; a loop never loads onto a pad");

        int size = 0;
        const auto* json = SixteenKitData::getNamedResource ("manifest_json", size);
        const auto manifest = juce::JSON::parse (juce::String::fromUTF8 (json, size));
        auto p = std::unique_ptr<SixteenProcessor> (dynamic_cast<SixteenProcessor*> (createPluginFilter()));
        int heard = 0, loops = 0;

        for (const auto& file : *manifest["files"].getArray())
        {
            const auto name = file["name"].toString();
            expect (p->getEngine().audition (name), name + " auditions");
            expectWithinAbsoluteError (p->getEngine().auditionSeconds (name), (double) file["seconds"], 0.01);
            loops += file["kind"].toString() == "loop" ? 1 : 0;
            ++heard;
        }

        expectEquals (heard, 19);
        expectEquals (loops, 3);
        expect (! p->getEngine().audition ("no_such_sound"));
        expect (! p->getEngine().loadFactory (0, "loop_swung_90").ok, "loops are not pad sounds");
        expect (p->getEngine().loadFactory (0, "kick_deep").ok);
    }

    void testInstrumentLayouts()
    {
        beginTest ("instrument layouts (spec 1): no input and stereo out only; mono out is refused");
        auto p = std::unique_ptr<juce::AudioProcessor> (createPluginFilter());
        const auto layout = [] (juce::AudioChannelSet in, juce::AudioChannelSet out)
        {
            juce::AudioProcessor::BusesLayout l;

            if (! in.isDisabled())
                l.inputBuses.add (in);

            l.outputBuses.add (out);
            return l;
        };

        expect (p->checkBusesLayoutSupported (layout ({}, juce::AudioChannelSet::stereo())), "no input, stereo out");
        expect (! p->checkBusesLayoutSupported (layout ({}, juce::AudioChannelSet::mono())), "mono out refused");
        expect (! p->checkBusesLayoutSupported (layout (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo())),
                "no audio input");
    }

    /** A saved state with only the given synth active (pads on) and one pattern step. */
    static juce::MemoryBlock stateTestRackState (int activeSynth, int pad, int step)
    {
        auto p = std::unique_ptr<SixteenProcessor> (dynamic_cast<SixteenProcessor*> (createPluginFilter()));
        auto& engine = p->getEngine();

        for (int s = 0; s < dspcore::numSynths; ++s)
            engine.setActive (dspcore::synthId (s), s == activeSynth);

        dspcore::Sequencer::Pattern pattern {};
        pattern[(size_t) step] = 100;
        engine.setPattern (pad, pattern);
        juce::MemoryBlock saved;
        p->getStateInformation (saved);
        return saved;
    }

    /** Hosts call setStateInformation off the message thread (pluginval at high strictness does). */
    void testRestoreOffMessageThread()
    {
        beginTest ("setStateInformation from a non-message thread while the message thread changes the rack, patterns and "
                   "effect types and audio renders: no race (TSan), get right after set returns the restored state, "
                   "and the graph is rewired once the message thread runs");

        const auto s1 = stateTestRackState (1, 2, 4), s2 = stateTestRackState (2, 5, 9);   // synth 2 only / synth 3 only
        auto proc = std::unique_ptr<SixteenProcessor> (dynamic_cast<SixteenProcessor*> (createPluginFilter()));
        proc->prepareToPlay (stateTestFs, stateTestBlock);

        std::atomic<bool> stop { false }, restoresDone { false };
        std::thread audio ([&] { stateTestAudioLoop (*proc, stop); });

        std::thread restorer ([&]
        {
            for (int i = 0; i < 30; ++i)
            {
                const auto& s = i % 2 == 0 ? s1 : s2;
                proc->setStateInformation (s.getData(), (int) s.getSize());
                juce::MemoryBlock got;
                proc->getStateInformation (got);   // not compared: the message thread writes at the same time
            }

            restoresDone = true;
        });

        stateTestMessageWrites (proc->getEngine(), restoresDone);
        restorer.join();

        juce::MemoryBlock got;
        std::thread last ([&] { proc->setStateInformation (s1.getData(), (int) s1.getSize()); proc->getStateInformation (got); });
        last.join();
        expect (got == s1, "get right after an off-thread set returns the restored state");

        stateTestPump (300);   // the posted rewiring and the queued pad loads run
        stop = true;
        audio.join();
        juce::MemoryBlock settled;
        proc->getStateInformation (settled);
        expect (settled == s1, "the restored state is kept once the message thread has run");

        stateTestQuiet (*proc, 280);   // about 3 s for the audio thread's release tails
        expectLessOrEqual (stateTestNotePeak (*proc, 4), 1.0e-6f, "synth 3 (inactive in the restored state) is silent");
        expectGreaterThan (stateTestNotePeak (*proc, 3), 0.01f, "synth 2 (active) sounds: the graph was rewired");
    }

    /** The audio thread for the race test: a note on and off per block on channels 2 to 4 (the synths). */
    static void stateTestAudioLoop (juce::AudioProcessor& p, const std::atomic<bool>& stop)
    {
        juce::AudioBuffer<float> buffer (2, stateTestBlock);
        juce::MidiBuffer midi;

        for (int b = 0; ! stop.load(); ++b)
        {
            buffer.clear();
            midi.clear();
            midi.addEvent (juce::MidiMessage::noteOn (2 + b % 3, 48 + b % 12, (juce::uint8) 90), 0);
            midi.addEvent (juce::MidiMessage::noteOff (2 + b % 3, 48 + b % 12), stateTestBlock - 1);
            p.processBlock (buffer, midi);
        }
    }

    /** The message thread for the race test: random rack, pattern and effect-type changes until `done`. */
    static void stateTestMessageWrites (dspcore::Engine& engine, const std::atomic<bool>& done)
    {
        juce::Random r (3);

        while (! done.load())
        {
            engine.setActive (dspcore::synthId (r.nextInt (dspcore::numSynths)), r.nextBool());
            dspcore::Sequencer::Pattern pattern {};
            pattern[(size_t) r.nextInt (16)] = (uint8_t) (1 + r.nextInt (127));
            engine.setPattern (r.nextInt (dspcore::numPads), pattern);
            engine.setEffectType (r.nextInt (dspcore::numFx), r.nextInt (8));
            stateTestPump (1);
        }
    }

    static void stateTestQuiet (juce::AudioProcessor& p, int blocks)
    {
        juce::AudioBuffer<float> buffer (2, stateTestBlock);

        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer none;
            buffer.clear();
            p.processBlock (buffer, none);
        }
    }

    /** Peak of a note-on (note 60) on `channel` over about 0.2 s. */
    static float stateTestNotePeak (juce::AudioProcessor& p, int channel)
    {
        juce::AudioBuffer<float> buffer (2, stateTestBlock);
        float peak = 0.0f;

        for (int b = 0; b < 20; ++b)
        {
            juce::MidiBuffer midi;

            if (b == 0)
                midi.addEvent (juce::MidiMessage::noteOn (channel, 60, (juce::uint8) 100), 0);
            else if (b == 19)
                midi.addEvent (juce::MidiMessage::noteOff (channel, 60), 0);

            buffer.clear();
            p.processBlock (buffer, midi);
            peak = juce::jmax (peak, buffer.getMagnitude (0, stateTestBlock));
        }

        return peak;
    }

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
