#include <dsp_core/dsp_core.h>

#include <atomic>
#include <thread>

// Threads (CLAUDE.md 5, design 6.10): the audio thread renders the whole engine while the message thread moves
// parameters, changes the active set and effect types, saves and restores state and collects garbage, and a loader
// thread loads pad samples. Built for TSan in build/tsan; in the other builds it checks the output stays finite.
namespace
{
    using dspcore::DeviceId;
    using dspcore::Engine;

    struct ThreadRig
    {
        ThreadRig()
        {
            juce::MessageManager::getInstance();   // this thread is the message thread
            refs = dspcore::addParameters (all);
            engine = std::make_unique<Engine> (refs, false);

            for (int i = 0; i < dspcore::numDeviceIds; ++i)
                engine->setActive ((DeviceId) i, true);

            dspcore::Sequencer::Pattern steps {};
            for (size_t i = 0; i < 16; i += 2)
                steps[i] = 100;

            engine->sequencer().setPattern (0, steps);
            refs.seq.play->setValueNotifyingHost (1.0f);
            engine->prepare (48000.0, 512);
        }

        /** Audio thread: random block sizes with pad and synth notes until `stop`. Returns false on a non-finite sample. */
        bool render (const std::atomic<bool>& stop)
        {
            juce::AudioBuffer<float> host (2, 512);
            juce::MidiBuffer midi;
            midi.ensureSize (256);
            juce::Random r (7);
            auto finite = true;

            for (int count = 0; ! stop.load(); ++count)
            {
                const auto n = 1 + r.nextInt (512);
                juce::AudioBuffer<float> audio (host.getArrayOfWritePointers(), 2, 0, n);
                audio.clear();
                midi.clear();
                midi.addEvent (juce::MidiMessage::noteOn (1, 36 + count % 16, (juce::uint8) 100), 0);
                midi.addEvent (juce::MidiMessage::noteOn (2 + count % 3, 48 + count % 12, (juce::uint8) 90), n - 1);
                engine->process (audio, midi, nullptr);

                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < n; ++i)
                        finite = finite && std::isfinite (audio.getSample (ch, i));
            }

            return finite;
        }

        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        dspcore::ParamRefs refs;
        std::unique_ptr<Engine> engine;
    };

    juce::File threadTestKit() { return juce::File (__FILE__).getParentDirectory().getChildFile ("../../samples/factory/kit"); }
}

class EngineThreadTests final : public juce::UnitTest
{
public:
    EngineThreadTests() : juce::UnitTest ("Engine threads", "dsp_rt") {}

    void runTest() override
    {
        beginTest ("audio renders while the message thread moves parameters, saves state and collects garbage, "
                   "and a loader thread loads samples");

        ThreadRig rig;
        const auto kit = threadTestKit().findChildFiles (juce::File::findFiles, false, "*.wav");
        expect (kit.size() == 16, "the factory kit has 16 sounds");

        std::atomic<bool> stop { false }, finite { true };
        std::thread audio ([&] { finite = rig.render (stop); });
        std::thread loader ([&]
        {
            for (int round = 0; round < 3; ++round)
                for (int pad = 0; pad < kit.size(); ++pad)
                    rig.engine->loadFile (pad, kit[(pad + round) % kit.size()]);
        });

        moveEverything (rig);
        loader.join();
        stop = true;
        audio.join();
        rig.engine->samples().collectGarbage();

        expect (finite.load(), "every output sample finite");
        logMessage ("pads with a sample after the run: " + juce::String (loadedPads (rig)));
        expectEquals (loadedPads (rig), 16);
    }

private:
    /** Message thread, about 2 s: every parameter to a random value, the active set, effect types, state round trips. */
    static void moveEverything (ThreadRig& rig)
    {
        juce::Random r (11);

        for (int round = 0; round < 40; ++round)
        {
            for (auto& p : rig.all)
                if (p->getParameterID() != "seq_play")
                    p->setValueNotifyingHost (r.nextFloat());

            rig.engine->setActive ((DeviceId) ((int) DeviceId::synth1 + round % 3), round % 2 == 0);
            rig.engine->setEffectType (round % 8, round % 8);

            if (round % 10 == 9)
                rig.engine->restoreState (rig.engine->saveState());

            rig.engine->samples().collectGarbage();
            std::this_thread::sleep_for (std::chrono::milliseconds (50));
        }
    }

    static int loadedPads (ThreadRig& rig)
    {
        auto n = 0;

        for (int pad = 0; pad < 16; ++pad)
            n += rig.engine->padSampleRef (pad).kind == dspcore::PadSampleRef::Kind::file ? 1 : 0;

        return n;
    }
};

static EngineThreadTests engineThreadTests;
