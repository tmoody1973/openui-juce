#include <dsp_core/dsp_core.h>

#include <cmath>
#include <map>
#include <set>
#include <thread>

// The engine (task 12): active set, pads and synth through the graph, block splitting, the effect target's
// input guard, saved state, the playhead, latency and sample-store release.
namespace
{
    using dspcore::DeviceId;
    using dspcore::Engine;

    constexpr double engineTestFs = 48000.0;

    /** A mono 32-bit float WAV in memory: a decaying 1 kHz tone of `seconds`, amplitude `level`. */
    juce::MemoryBlock engineTestWav (double seconds, float level)
    {
        const auto frames = (int) std::lround (seconds * engineTestFs);
        juce::AudioBuffer<float> buf (1, frames);

        for (int i = 0; i < frames; ++i)
            buf.setSample (0, i, level * std::exp (-6.0f * (float) i / (float) frames)
                                       * std::sin (2.0f * juce::MathConstants<float>::pi * 1000.0f * (float) i / (float) engineTestFs));

        juce::MemoryBlock block;
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream> (block, false);
            auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                           .withSampleRate (engineTestFs)
                                                           .withNumChannels (1)
                                                           .withBitsPerSample (32)
                                                           .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
            writer->writeFromAudioSampleBuffer (buf, 0, frames);
        }
        return block;
    }

    /** Two factory sounds, like the processor's BinaryData lookup. */
    const std::map<juce::String, juce::MemoryBlock>& engineTestKit()
    {
        static const std::map<juce::String, juce::MemoryBlock> kit { { "kick_deep", engineTestWav (0.20, 0.9f) },
                                                                     { "clap", engineTestWav (0.10, 0.5f) } };
        return kit;
    }

    Engine::FactorySound engineTestLookup (const juce::String& name)
    {
        const auto& kit = engineTestKit();
        const auto it = kit.find (name);
        return it == kit.end() ? Engine::FactorySound {} : Engine::FactorySound { it->second.getData(), it->second.getSize() };
    }

    /** A host playhead that reports a fixed tempo, playing, at a ppq the test sets. */
    struct EngineTestPlayHead final : public juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            info.setPpqPosition (ppq);
            info.setIsPlaying (true);
            return info;
        }

        double bpm = 140.0, ppq = 0.0;
    };

    /** The two playheads of the host-Stop ruling: Standalone's AudioProcessorPlayer (time only, not playing:
        juce_AudioProcessorPlayer.cpp:286-293), or a DAW that is stopped (ppq and BPM, not playing). */
    struct EngineTestStillHead final : public juce::AudioPlayHead
    {
        explicit EngineTestStillHead (bool daw) : stoppedDaw (daw) {}

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setTimeInSamples (0);
            info.setTimeInSeconds (0.0);

            if (stoppedDaw)
            {
                info.setBpm (140.0);
                info.setPpqPosition (8.0);
            }

            return info;
        }

        const bool stoppedDaw;
    };

    struct EngineRig
    {
        explicit EngineRig (bool effect = false)
        {
            refs = dspcore::addParameters (all);
            engine = std::make_unique<Engine> (refs, effect, engineTestLookup);
        }

        /** Processes [0, total) in blocks of `block` with `midi` (absolute sample positions) and `input` on both
            channels (or silence). Returns the left channel. */
        std::vector<float> run (int total, int block, const juce::MidiBuffer& midi = {},
                                const std::vector<float>* input = nullptr, const juce::AudioPlayHead* head = nullptr,
                                EngineTestPlayHead* moving = nullptr)
        {
            std::vector<float> out;

            for (int pos = 0; pos < total; pos += block)
            {
                const auto n = juce::jmin (block, total - pos);

                if (moving != nullptr)   // a host playhead that advances with every host block
                {
                    moving->ppq = (double) pos * moving->bpm / (60.0 * engineTestFs);
                    head = moving;
                }

                juce::AudioBuffer<float> audio (2, n);
                audio.clear();

                if (input != nullptr)
                    for (int ch = 0; ch < 2; ++ch)
                        audio.copyFrom (ch, 0, input->data() + pos, n);

                juce::MidiBuffer chunk;
                chunk.addEvents (midi, pos, n, -pos);
                engine->process (audio, chunk, head);
                out.insert (out.end(), audio.getReadPointer (0), audio.getReadPointer (0) + n);
            }

            return out;
        }

        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        dspcore::ParamRefs refs;
        std::unique_ptr<Engine> engine;
    };

    juce::MidiBuffer engineTestNote (int channel, int note, int sample)
    {
        juce::MidiBuffer b;
        b.addEvent (juce::MidiMessage::noteOn (channel, note, (juce::uint8) 100), sample);
        return b;
    }

    float engineTestPeak (const std::vector<float>& x, size_t from = 0)
    {
        float peak = 0.0f;

        for (auto i = from; i < x.size(); ++i)
            peak = std::max (peak, std::abs (x[i]));

        return peak;
    }

    /** Frequency from rising zero crossings (linear interpolation) in x[from, to). */
    double engineTestFrequency (const std::vector<float>& x, size_t from, size_t to)
    {
        double first = -1.0, last = -1.0;
        int count = 0;

        for (auto i = from + 1; i < to; ++i)
            if (x[i - 1] < 0.0f && x[i] >= 0.0f)
            {
                const auto t = (double) (i - 1) + (double) -x[i - 1] / (double) (x[i] - x[i - 1]);
                first = first < 0.0 ? t : first;
                last = t;
                ++count;
            }

        return count > 1 ? (count - 1) * engineTestFs / (last - first) : 0.0;
    }
}

class EngineTests final : public juce::UnitTest
{
public:
    EngineTests() : juce::UnitTest ("Engine", "dsp_core") {}

    void runTest() override
    {
        testFreshActiveSet();
        testPadPlays();
        testSynthPitch();
        testInactiveSynthIsSilent();
        testZeroSampleBlock();
        testSplitIsBitExact();
        testSplitWithMovingClock();
        testNonFiniteInput();
        testSaveRestore();
        testRestoredPatternsReachTheAudioThread();
        testRestoreDuringKitLoad();
        testRestoreClearsPadWithoutSource();
        testPlayHead();
        testHostStopSilencesThePattern();
        testMonoEffect();
        testLatency();
        testReleaseStopsTheEpoch();
        testPostedNotePlaysAtSampleZero();
        testPostedNotesRouteLikeMidi();
        testPostedNoteChannel();
        testInboxFullDropsNewest();
        testPadHitCountsFollowPattern();
        testMidiNoteCountsOnItsPad();
    }

private:
    void testFreshActiveSet()
    {
        beginTest ("a fresh engine has pads and synth 1 active (design 6.10.1), the master always; the effect target adds its input");
        EngineRig synth, effect (true);

        for (int i = 0; i < dspcore::numDeviceIds; ++i)
        {
            const auto id = (DeviceId) i;
            const auto fresh = id == DeviceId::pads || id == DeviceId::synth1 || id == DeviceId::master;
            expect (synth.engine->isActive (id) == fresh, dspcore::deviceName (id));
            expect (effect.engine->isActive (id) == (fresh || id == DeviceId::input), "effect " + dspcore::deviceName (id));
        }

        synth.engine->setActive (DeviceId::master, false);
        synth.engine->setActive (DeviceId::input, true);
        expect (synth.engine->isActive (DeviceId::master) && ! synth.engine->isActive (DeviceId::input), "master stays, no input in the instrument");
    }

    void testPadHitCountsFollowPattern()
    {
        beginTest ("pad hit counts follow a playing pattern");
        EngineRig rig;
        rig.engine->prepare (engineTestFs, 512);

        const std::array<std::pair<int, size_t>, 3> plan { { { 0, 4 }, { 2, 8 }, { 6, 2 } } };   // pad index, step spacing

        for (const auto& [pad, spacing] : plan)
        {
            expect (rig.engine->loadFactory (pad, "kick_deep").ok);
            dspcore::Sequencer::Pattern steps {};

            for (size_t i = 0; i < 16; i += spacing)
                steps[i] = 100;

            rig.engine->sequencer().setPattern (pad, steps);
        }

        for (int pad = 0; pad < dspcore::numPads; ++pad)
            expectEquals ((int) rig.engine->padHitCount (pad), 0, "nothing has played yet");

        rig.refs.seq.play->setValueNotifyingHost (1.0f);   // no host transport: the internal clock
        const auto bar = (int) (16.0 * engineTestFs * 60.0 / (4.0 * rig.refs.seq.tempo->get()));
        rig.run ((int) (bar * 0.99), 512);                 // every step of one bar, none of the next

        expectEquals ((int) rig.engine->padHitCount (0), 4, "pad 1: steps 1, 5, 9, 13");
        expectEquals ((int) rig.engine->padHitCount (2), 2, "pad 3: steps 1, 9");
        expectEquals ((int) rig.engine->padHitCount (6), 8, "pad 7: every other step");

        for (int pad = 0; pad < dspcore::numPads; ++pad)
            if (pad != 0 && pad != 2 && pad != 6)
                expectEquals ((int) rig.engine->padHitCount (pad), 0, "pad " + juce::String (pad + 1) + " never played");
    }

    void testMidiNoteCountsOnItsPad()
    {
        beginTest ("a MIDI note lights its pad");
        EngineRig rig;
        rig.engine->prepare (engineTestFs, 512);

        for (int n = 0; n < dspcore::numPads; ++n)
        {
            expect (rig.engine->loadFactory (n, "kick_deep").ok);
            rig.run (512, 512, engineTestNote (1, 36 + n, 0));
            expectEquals ((int) rig.engine->padHitCount (n), 1, "note " + juce::String (36 + n) + " counts on pad " + juce::String (n + 1));

            if (n + 1 < dspcore::numPads)
                expectEquals ((int) rig.engine->padHitCount (n + 1), 0, "and on no later pad");
        }

        rig.engine->postNote (36, 100);   // the message-thread inbox counts too
        rig.run (512, 512);
        expectEquals ((int) rig.engine->padHitCount (0), 2, "a posted note");
    }

    void testPadPlays()
    {
        beginTest ("note 36 on channel 1 plays pad 1 through the graph");
        EngineRig rig;
        rig.engine->prepare (engineTestFs, 512);
        expect (rig.engine->loadFactory (0, "kick_deep").ok);
        expectEquals (engineTestPeak (rig.run (4800, 512)), 0.0f, "silent before the note");
        const auto y = rig.run (9600, 512, engineTestNote (1, 36, 0));
        expectGreaterThan (engineTestPeak (y), 0.05f);
    }

    void testSynthPitch()
    {
        beginTest ("note 60 on channel 1 plays synth 1 at 261.63 Hz +- 0.1 cent");
        EngineRig rig;
        rig.engine->prepare (engineTestFs, 512);
        const auto y = rig.run (72000, 512, engineTestNote (1, 60, 0));
        const auto f = engineTestFrequency (y, 12000, 60000);
        const auto cents = 1200.0 * std::log2 (f / (440.0 * std::pow (2.0, -9.0 / 12.0)));
        logMessage ("measured " + juce::String (f, 4) + " Hz, " + juce::String (cents, 5) + " cent");
        expectGreaterThan (engineTestPeak (y, 12000), 0.1f);
        expectWithinAbsoluteError (cents, 0.0, 0.1);
    }

    void testInactiveSynthIsSilent()
    {
        beginTest ("with no synth active, note 60 on channel 1 is silent");
        EngineRig rig;
        rig.engine->setActive (DeviceId::synth1, false);
        rig.engine->prepare (engineTestFs, 512);
        expectEquals (engineTestPeak (rig.run (9600, 512, engineTestNote (1, 60, 0))), 0.0f);
    }

    void testZeroSampleBlock()
    {
        beginTest ("a 0-sample block returns at once: no state change, MIDI untouched");
        EngineRig a, b;
        a.engine->prepare (engineTestFs, 512);
        b.engine->prepare (engineTestFs, 512);

        juce::AudioBuffer<float> empty (2, 0);
        auto midi = engineTestNote (1, 60, 0);
        a.engine->process (empty, midi, nullptr);
        expectEquals (midi.getNumEvents(), 1);

        const auto notes = engineTestNote (1, 64, 30);
        expect (a.run (4096, 512, notes) == b.run (4096, 512, notes), "same output as an engine that never saw it");
    }

    void testSplitIsBitExact()
    {
        beginTest ("a 4096-sample block into an engine prepared for 512 equals eight 512 blocks, bit for bit");
        EngineRig big, small;
        juce::MidiBuffer notes;
        notes.addEvents (engineTestNote (1, 36, 100), 0, -1, 0);
        notes.addEvents (engineTestNote (1, 60, 1000), 0, -1, 0);
        notes.addEvents (engineTestNote (1, 72, 3000), 0, -1, 0);

        for (auto* rig : { &big, &small })
        {
            rig->engine->prepare (engineTestFs, 512);
            rig->engine->loadFactory (0, "kick_deep");
        }

        const auto a = big.run (8192, 4096, notes);
        const auto c = small.run (8192, 512, notes);
        expectGreaterThan (engineTestPeak (a), 0.05f);
        expect (a == c, "bit-identical");
    }

    void testSplitWithMovingClock()
    {
        beginTest ("with a moving host clock and a pattern playing, a 4096 block equals eight 512 blocks; same onsets");
        EngineRig big, small;
        EngineTestPlayHead headBig, headSmall;
        dspcore::Sequencer::Pattern steps {};
        for (size_t i = 0; i < 16; i += 2)             // every other 16th: 10286 samples apart, so onsets fall in
            steps[i] = 100;                            // every chunk position of a 4096 block, not only its first

        for (auto* rig : { &big, &small })
        {
            rig->engine->prepare (engineTestFs, 512);
            rig->engine->loadFactory (0, "kick_deep");
            rig->engine->sequencer().setPattern (0, steps);
            rig->refs.seq.play->setValueNotifyingHost (1.0f);
        }

        const auto total = 4096 * 21;   // one bar at 140 BPM is 82286 samples
        const auto a = big.run (total, 4096, {}, nullptr, nullptr, &headBig);
        const auto c = small.run (total, 512, {}, nullptr, nullptr, &headSmall);
        const auto onsetsA = onsets (a), onsetsC = onsets (c);
        expect (a == c, "bit-identical");
        expect (onsetsA == onsetsC, "same onsets");
        expectEquals ((int) onsetsA.size(), 9, "8 steps of bar 1 and step 1 of bar 2");
    }

    /** Samples where the output rises above 0.01 after 1000 samples below it. */
    static std::vector<size_t> onsets (const std::vector<float>& x)
    {
        std::vector<size_t> at;
        size_t quiet = 1000;

        for (size_t i = 0; i < x.size(); ++i)
        {
            if (std::abs (x[i]) > 0.01f && quiet >= 1000)
                at.push_back (i);

            quiet = std::abs (x[i]) > 0.01f ? 0 : quiet + 1;
        }

        return at;
    }

    void testNonFiniteInput()
    {
        beginTest ("effect target: NaN and inf input give finite output in that block and every later one");
        EngineRig rig (true);
        rig.engine->prepare (engineTestFs, 512);
        std::vector<float> x (512 * 12);

        for (size_t i = 0; i < x.size(); ++i)
            x[i] = 0.25f * std::sin (0.05f * (float) i);

        x[100] = std::numeric_limits<float>::quiet_NaN();
        x[200] = std::numeric_limits<float>::infinity();
        x[300] = -std::numeric_limits<float>::infinity();
        const auto y = rig.run ((int) x.size(), 512, {}, &x);
        expect (std::all_of (y.begin(), y.end(), [] (float v) { return std::isfinite (v); }), "all finite");
        expectGreaterThan (engineTestPeak (y, 2048), 0.1f, "the input still reaches the output");
    }

    void testSaveRestore()
    {
        beginTest ("save, restore into a new engine: active set, pad sample names and patterns are equal");
        const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("engine-test", ".wav");
        file.replaceWithData (engineTestKit().at ("clap").getData(), engineTestKit().at ("clap").getSize());

        EngineRig a;
        a.engine->setActive (DeviceId::synth1, false);
        a.engine->setActive (DeviceId::synth3, true);
        a.engine->setActive (DeviceId::fx2, true);
        expect (a.engine->loadFactory (0, "kick_deep").ok);
        expect (a.engine->loadFactory (5, "clap").ok);
        expect (a.engine->loadFile (9, file).ok);

        for (const auto pad : { 0, 5, 15 })
        {
            dspcore::Sequencer::Pattern p {};
            p[(size_t) pad] = (uint8_t) (10 + pad);
            p[63] = 127;
            a.engine->sequencer().setPattern (pad, p);
        }

        const auto tree = a.engine->saveState();
        expect (tree.hasType (dspcore::savedstate::root));

        for (const auto& child : { dspcore::savedstate::rack, dspcore::savedstate::padsNode, dspcore::savedstate::patternsNode,
                                   dspcore::savedstate::panel, dspcore::savedstate::connections })
            expect (tree.getChildWithName (child).isValid(), child.toString());

        EngineRig b;
        const auto data = writeTree (tree);
        b.engine->restoreState (juce::ValueTree::readFromData (data.getData(), data.getSize()));
        expect (b.engine->loadPadSampleRefs().isEmpty(), "every pad reloads");
        compareEngines (*a.engine, *b.engine);
        file.deleteFile();
    }

    static juce::MemoryBlock writeTree (const juce::ValueTree& tree)
    {
        juce::MemoryBlock data;
        juce::MemoryOutputStream stream (data, false);
        tree.writeToStream (stream);
        return data;
    }

    void compareEngines (Engine& a, Engine& b)
    {
        for (int i = 0; i < dspcore::numDeviceIds; ++i)
            expect (a.isActive ((DeviceId) i) == b.isActive ((DeviceId) i), dspcore::deviceName ((DeviceId) i));

        for (int pad = 0; pad < dspcore::numPads; ++pad)
        {
            const auto* x = a.samples().current (pad);
            const auto* y = b.samples().current (pad);
            expect ((x == nullptr) == (y == nullptr), "pad " + juce::String (pad + 1) + " loaded");

            if (x != nullptr && y != nullptr)
                expectEquals (y->name, x->name);

            expect (a.padSampleRef (pad) == b.padSampleRef (pad), "pad " + juce::String (pad + 1) + " source");
            expect (a.sequencer().storedPattern (pad) == b.sequencer().storedPattern (pad), "pad " + juce::String (pad + 1) + " pattern");
        }

        expect (b.samples().current (9) != nullptr && b.padSampleRef (9).kind == dspcore::PadSampleRef::Kind::file, "pad 10 from its path");
    }

    void testRestoredPatternsReachTheAudioThread()
    {
        beginTest ("restoreState with 16 patterns before prepare: all 16 play once the audio runs");
        dspcore::RackState state;

        for (int pad = 0; pad < dspcore::numPads; ++pad)
            state.patterns[(size_t) pad][(size_t) pad] = 100;   // pad p plays on step p

        EngineRig rig;
        rig.engine->restoreState (dspcore::savedstate::write (state));
        rig.engine->prepare (engineTestFs, 512);
        rig.refs.seq.play->setValueNotifyingHost (1.0f);

        auto& seq = rig.engine->sequencer();
        std::set<std::pair<int, int>> fired;
        const auto bar = (int) std::ceil (16.0 * engineTestFs * 60.0 / (4.0 * rig.refs.seq.tempo->get()));

        for (int pos = 0; pos < bar; pos += 512)
        {
            seq.beginBlock (512);
            dspcore::SeqEvent e;

            while (seq.next (512, e))
                fired.insert ({ e.pad, e.step });

            seq.endBlock();
        }

        std::set<std::pair<int, int>> expected;

        for (int pad = 0; pad < dspcore::numPads; ++pad)
            expected.insert ({ pad, pad });

        expect (fired == expected, "each pad on its own step, " + juce::String ((int) fired.size()) + " fired");
    }

    void testRestoreDuringKitLoad()
    {
        beginTest ("restoreState while the kit load is decoding pad 3: the restored source and sample win");
        juce::WaitableEvent entered, release;
        std::atomic<bool> hold { true };
        EngineRig rig;
        rig.engine = std::make_unique<Engine> (rig.refs, false, [&] (const juce::String& name)
        {
            if (name == "kick_deep" && hold.exchange (false))   // the loader, mid-load, held by the test
            {
                entered.signal();
                release.wait (5000);
            }

            return engineTestLookup (name);
        });
        rig.engine->prepare (engineTestFs, 512);
        rig.engine->setPadSampleRef (2, { dspcore::PadSampleRef::Kind::factory, "kick_deep" });   // the kit
        std::thread kitLoad ([&] { rig.engine->loadPadSampleRefs(); });
        expect (entered.wait (5000), "the kit load reached pad 3");

        dspcore::RackState saved;
        saved.active[(size_t) DeviceId::pads] = saved.active[(size_t) DeviceId::synth1] = true;
        saved.pads[2] = { dspcore::PadSampleRef::Kind::factory, "clap" };
        rig.engine->restoreState (dspcore::savedstate::write (saved));
        release.signal();
        kitLoad.join();
        rig.engine->loadPadSampleRefs();   // the processor queues this after every restore

        expect (rig.engine->padSampleRef (2) == saved.pads[2], "restored source kept");
        const auto pad3 = rig.engine->saveState().getChildWithName (dspcore::savedstate::padsNode).getChildWithProperty ("index", 3);
        expectEquals (pad3.getProperty ("factory").toString(), juce::String ("clap"), "saved again as restored");
        expect (rig.engine->samples().current (2) != nullptr && rig.engine->samples().current (2)->name == "clap", "the restored sample plays");
    }

    void testRestoreClearsPadWithoutSource()
    {
        beginTest ("restoreState with no source for pad 1 clears its sample: silent, and the next save omits it");
        EngineRig rig;
        rig.engine->prepare (engineTestFs, 512);
        expect (rig.engine->loadFactory (0, "kick_deep").ok);

        auto tree = rig.engine->saveState();
        auto pads = tree.getChildWithName (dspcore::savedstate::padsNode);
        pads.removeChild (pads.getChildWithProperty ("index", 1), nullptr);
        rig.engine->restoreState (tree);
        rig.engine->loadPadSampleRefs();

        expect (rig.engine->samples().current (0) == nullptr, "pad 1 empty");
        expect (rig.engine->padSampleRef (0).kind == dspcore::PadSampleRef::Kind::none);
        expectEquals (engineTestPeak (rig.run (8192, 512, engineTestNote (1, 36, 0))), 0.0f, "note 36 silent");
        expect (! rig.engine->saveState().getChildWithName (dspcore::savedstate::padsNode).getChildWithProperty ("index", 1).isValid(),
                "not saved");
    }

    void testPlayHead()
    {
        beginTest ("the playhead drives the sequencer clock every block; a null playhead means the internal clock");
        EngineRig rig;
        rig.engine->prepare (engineTestFs, 512);
        EngineTestPlayHead head;
        rig.run (1024, 512, {}, nullptr, &head);
        expect (rig.engine->sequencer().clock().hostMode(), "host mode");
        expectEquals (rig.engine->sequencer().currentBpm(), 140.0);

        rig.run (1024, 512);
        expect (! rig.engine->sequencer().clock().hostMode(), "internal clock");
        expectEquals (rig.engine->sequencer().currentBpm(), (double) rig.refs.seq.tempo->get());
    }

    /** Controller ruling (Task 14): a reported transport owns play and stop; no transport means seq_play. */
    void testHostStopSilencesThePattern()
    {
        for (const auto stoppedDaw : { false, true })
        {
            beginTest (stoppedDaw ? "a stopped DAW (ppq + BPM, not playing) with seq_play on: the pattern does not play"
                                  : "Standalone's playhead (time only, not playing) with seq_play on: the internal clock plays the pattern");
            EngineRig rig;
            rig.engine->prepare (engineTestFs, 512);
            rig.engine->loadFactory (0, "kick_deep");
            dspcore::Sequencer::Pattern steps {};
            for (size_t i = 0; i < 16; i += 2)   // every other 16th, 15652 samples apart: each onset stands alone
                steps[i] = 100;

            rig.engine->sequencer().setPattern (0, steps);
            rig.refs.seq.play->setValueNotifyingHost (1.0f);
            EngineTestStillHead head (stoppedDaw);

            const auto out = rig.run (48000, 512, {}, nullptr, &head);   // 1 s: steps 1, 3, 5, 7 at 92 BPM
            expect (rig.engine->sequencer().clock().hostMode() == false, "not following a host ppq");

            if (stoppedDaw)
                expectEquals (engineTestPeak (out), 0.0f, "silent");
            else
                expectEquals ((int) onsets (out).size(), 4, "steps 1, 3, 5, 7");
        }
    }

    /** Spec 1, effect target: mono in feeds both channels; mono out is (L+R)/2. */
    /** A 440 Hz sine with a little noise, so the effect chain sees more than one tone. */
    static std::vector<float> monoTestSignal (int total)
    {
        std::vector<float> x ((size_t) total);
        juce::Random noise (5);

        for (size_t i = 0; i < x.size(); ++i)
            x[i] = 0.25f * std::sin (2.0f * juce::MathConstants<float>::pi * 440.0f * (float) i / (float) engineTestFs)
                   + 0.05f * (noise.nextFloat() - 0.5f);

        return x;
    }

    void testMonoEffect()
    {
        beginTest ("effect target, mono in and out: equals (L+R)/2 of the stereo render of the same signal on both channels, "
                   "with a hard-left pad playing (<= 1e-6, X1)");
        constexpr int total = 96000;
        const auto x = monoTestSignal (total);
        EngineRig stereo (true), mono (true);
        dspcore::Sequencer::Pattern steps {};
        for (size_t i = 0; i < 16; i += 4)
            steps[i] = 100;

        for (auto* rig : { &stereo, &mono })   // plus pad 1 panned hard left, so L and R differ
        {
            rig->engine->prepare (engineTestFs, 512);
            rig->engine->loadFactory (0, "kick_deep");
            rig->engine->setPattern (0, steps);
            rig->refs.seq.play->setValueNotifyingHost (1.0f);
            rig->refs.pad[0].pan->setValueNotifyingHost (0.0f);   // -1
        }
        const int sizes[] = { 512, 4096, 37, 1, 300 };   // 4096 is split into prepared-size chunks
        float worst = 0.0f, peak = 0.0f;

        for (int pos = 0, k = 0; pos < total; ++k)
        {
            const auto n = juce::jmin (sizes[k % 5], total - pos);
            juce::AudioBuffer<float> two (2, n), one (1, n);

            for (int ch = 0; ch < 2; ++ch)
                two.copyFrom (ch, 0, x.data() + pos, n);

            one.copyFrom (0, 0, x.data() + pos, n);
            juce::MidiBuffer none;
            stereo.engine->process (two, none, nullptr);
            mono.engine->process (one, none, nullptr);

            for (int i = 0; i < n; ++i)
            {
                const auto expected = 0.5f * (two.getSample (0, i) + two.getSample (1, i));
                worst = juce::jmax (worst, std::abs (one.getSample (0, i) - expected));
                peak = juce::jmax (peak, std::abs (expected));
            }

            pos += n;
        }

        logMessage ("mono vs (L+R)/2: max |diff| " + juce::String (worst) + ", stereo peak " + juce::String (peak));
        expectGreaterThan (peak, 0.1f, "the input reaches the output");
        expectLessOrEqual (worst, 1.0e-6f, "mono = (L+R)/2");
    }

    void testLatency()
    {
        beginTest ("reported latency is the master limiter's (spec 1: L = L_lim with no Drive slot connected)");
        EngineRig rig;
        rig.engine->prepare (engineTestFs, 512);
        dspcore::MasterDevice master (rig.refs.master);
        master.prepare (engineTestFs, 512);
        expectGreaterThan (master.latencySamples(), 0);
        expectEquals (rig.engine->latencySamples(), master.latencySamples());
    }

    void testReleaseStopsTheEpoch()
    {
        beginTest ("releaseResources marks the sample store inactive, so retired samples are freed at once");
        EngineRig rig;
        rig.engine->prepare (engineTestFs, 512);
        expect (rig.engine->loadFactory (0, "kick_deep").ok);
        expect (rig.engine->loadFactory (0, "clap").ok);   // retires the first
        const auto live = dspcore::SampleBuffer::live().load();

        rig.engine->samples().collectGarbage();
        expectEquals (dspcore::SampleBuffer::live().load(), live, "audio active, no blocks run: kept");

        rig.engine->releaseResources();
        rig.engine->samples().collectGarbage();
        expectEquals (dspcore::SampleBuffer::live().load(), live - 1, "after release: freed");
    }

    /** One block of `n` samples (left channel) with `midi` at block-relative positions. */
    static std::vector<float> oneBlock (Engine& engine, int n, const juce::MidiBuffer& midi = {})
    {
        juce::AudioBuffer<float> audio (2, n);
        audio.clear();
        auto in = midi;
        engine.process (audio, in, nullptr);
        return { audio.getReadPointer (0), audio.getReadPointer (0) + n };
    }

    void testPostedNotePlaysAtSampleZero()
    {
        beginTest ("posted note plays at sample 0 of the next block");
        EngineRig posted, incoming;

        for (auto* rig : { &posted, &incoming })
        {
            rig->engine->prepare (engineTestFs, 512);
            expect (rig->engine->loadFactory (0, "kick_deep").ok);
        }

        expectEquals (engineTestPeak (oneBlock (*posted.engine, 512)), 0.0f, "silent before the post");
        expect (posted.engine->postNote (36, 100));
        const auto a = oneBlock (*posted.engine, 512);
        const auto b = oneBlock (*incoming.engine, 512, engineTestNote (1, 36, 0));
        size_t firstSound = 0;
        while (firstSound < a.size() && std::abs (a[firstSound]) == 0.0f) ++firstSound;
        logMessage ("first non-zero sample " + juce::String ((int) firstSound) + ", latency " + juce::String (posted.engine->latencySamples()));
        // The master limiter's lookahead delays every output by latencySamples() (spec 1), so "sample 0" shows up
        // there: sound within 64 samples of the latency, and none before it.
        const auto latency = (size_t) posted.engine->latencySamples();
        expect (firstSound > latency && firstSound <= latency + 64, "onset is the note's sample 0 plus the latency");
        expect (a == b, "same block as an incoming note-on at sample 0");

        expectEquals (posted.engine->droppedNotes(), 0);
        testPadNoteOffEndsTheHold();
    }

    /** A pad note-off only clears the held flag, which is audible only while note repeat runs (Sequencer.cpp:263).
        Three rigs at 1/16 repeat: the note-off posted, the same note-off as incoming MIDI, and none (the repeats go on). */
    void testPadNoteOffEndsTheHold()
    {
        EngineRig posted, incoming, never;

        for (auto* rig : { &posted, &incoming, &never })
        {
            rig->refs.seq.repeat->setValueNotifyingHost (rig->refs.seq.repeat->convertTo0to1 (4.0f));   // 1/16
            rig->engine->prepare (engineTestFs, 512);
            rig->engine->loadFactory (0, "kick_deep");
        }

        juce::MidiBuffer off;
        off.addEvent (juce::MidiMessage::noteOff (1, 36), 0);
        std::vector<float> a, b, c;
        const auto append = [] (std::vector<float>& to, const std::vector<float>& from) { to.insert (to.end(), from.begin(), from.end()); };

        posted.engine->postNote (36, 100);
        append (a, oneBlock (*posted.engine, 512));
        append (b, oneBlock (*incoming.engine, 512, engineTestNote (1, 36, 0)));
        append (c, oneBlock (*never.engine, 512, engineTestNote (1, 36, 0)));

        for (int i = 0; i < 16; ++i)   // 8192 samples: past at least one 1/16 grid line at the default tempo
            for (auto [rig, out] : { std::pair { &posted, &a }, std::pair { &incoming, &b }, std::pair { &never, &c } })
                append (*out, oneBlock (*rig->engine, 512));

        posted.engine->postNote (36, 0);
        append (a, oneBlock (*posted.engine, 512));
        append (b, oneBlock (*incoming.engine, 512, off));
        append (c, oneBlock (*never.engine, 512));

        for (int i = 0; i < 40; ++i)   // long enough for further repeats to sound if the hold were still on
            for (auto [rig, out] : { std::pair { &posted, &a }, std::pair { &incoming, &b }, std::pair { &never, &c } })
                append (*out, oneBlock (*rig->engine, 512));

        beginTest ("posted pad note-off ends the hold like an incoming one (note repeat running)");
        expect (a == b, "posted note-off routed like incoming");
        expect (a != c, "the release is audible, so the comparison is not vacuous");
    }

    void testPostedNotesRouteLikeMidi()
    {
        beginTest ("posted notes route like incoming MIDI");
        EngineRig posted, incoming;

        for (auto* rig : { &posted, &incoming })
            rig->engine->prepare (engineTestFs, 512);

        expect (posted.engine->postNote (60, 100));
        const auto a = oneBlock (*posted.engine, 512);
        const auto b = oneBlock (*incoming.engine, 512, engineTestNote (1, 60, 0));
        expectGreaterThan (engineTestPeak (a), 0.0f, "the synth sounds");
        float worst = 0.0f;

        for (size_t i = 0; i < a.size(); ++i)
            worst = std::max (worst, std::abs (a[i] - b[i]));

        expectEquals (worst, 0.0f, "max difference");

        expect (posted.engine->postNote (60, 0));
        juce::MidiBuffer off;
        off.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
        const auto c = oneBlock (*posted.engine, 512), d = oneBlock (*incoming.engine, 512, off);
        expect (c == d, "synth note-off routed like incoming");

        EngineRig held;
        held.engine->prepare (engineTestFs, 512);
        oneBlock (*held.engine, 512, engineTestNote (1, 60, 0));
        expect (c != oneBlock (*held.engine, 512), "the release is audible, so the comparison is not vacuous");

        expect (! posted.engine->postNote (128, 100) && ! posted.engine->postNote (60, 128) && ! posted.engine->postNote (-1, 1),
                "out-of-range values are refused");
        expectEquals (posted.engine->droppedNotes(), 0, "a refusal is not a drop");
    }

    void testPostedNoteChannel()
    {
        beginTest ("postNote on channel 3 reaches synth 2 only");
        EngineRig posted, incoming, onlyOne;

        for (auto* rig : { &posted, &incoming, &onlyOne })
        {
            rig->engine->setActive (dspcore::DeviceId::synth2, rig != &onlyOne);
            rig->engine->prepare (engineTestFs, 512);
        }

        expect (posted.engine->postNote (60, 100, 3));
        const auto a = oneBlock (*posted.engine, 512);
        const auto b = oneBlock (*incoming.engine, 512, engineTestNote (3, 60, 0));
        expectGreaterThan (engineTestPeak (a), 0.0f, "synth 2 sounds");
        expect (a == b, "routed exactly like an incoming channel-3 note-on");

        // Synth 1 is active in every rig; the same post with synth 2 off is silent, so synth 1 did not play.
        expect (onlyOne.engine->postNote (60, 100, 3));
        expectEquals (engineTestPeak (oneBlock (*onlyOne.engine, 512)), 0.0f, "synth 1 stays silent");

        expect (! posted.engine->postNote (60, 100, 0) && ! posted.engine->postNote (60, 100, 17), "channels run 1 to 16");
        expect (posted.engine->postNote (60, 0, 3), "a note-off on the same channel");
    }

    void testInboxFullDropsNewest()
    {
        beginTest ("inbox full drops the newest and counts");
        EngineRig rig;
        rig.engine->prepare (engineTestFs, 512);
        int accepted = 0;

        for (int i = 0; i < Engine::noteInboxCapacity + 5; ++i)
            accepted += rig.engine->postNote (36 + (i % 16), 100) ? 1 : 0;

        expectEquals (accepted, Engine::noteInboxCapacity);
        expectEquals (rig.engine->droppedNotes(), 5);
        oneBlock (*rig.engine, 512);
        expect (rig.engine->postNote (36, 100), "room again after a block");
        expectEquals (rig.engine->droppedNotes(), 5, "the count stays");
    }
};

static EngineTests engineTests;
