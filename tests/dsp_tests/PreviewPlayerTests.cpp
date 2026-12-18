#include <dsp_core/dsp_core.h>

#include <cmath>
#include <map>

// Amendment 15: the preview player. One non-pad voice that plays a library sample once, at the file's own pitch,
// with the pad voice's 5 ms raised-cosine fades. Reference signals are the real factory files (the same ones
// EngineAllocTests and the pad tests use): kit/kick_deep.wav (48 kHz, mono, 0.65 s), kit/hat_closed.wav and
// loops/loop_swung_90.wav (48 kHz, stereo, 5.33 s). Nothing here is synthetic test audio.
namespace
{
    using dspcore::Engine;

    constexpr double previewFs = 48000.0;
    constexpr int fadeN = 240;   // 5 ms at 48 kHz

    juce::File previewFactoryDir()
    {
        return juce::File (__FILE__).getParentDirectory().getChildFile ("../../samples/factory");
    }

    /** The WAV bytes of a factory file by library name: "kick_deep" (kit) or "loop_swung_90" (loops). */
    const juce::MemoryBlock* previewBytes (const juce::String& name)
    {
        // The warm-up block makes JUCE's leak counter exist before this map completes, so it is destroyed after the map.
        static auto cache = [] { const juce::MemoryBlock warm; return std::map<juce::String, juce::MemoryBlock>(); }();
        const auto found = cache.find (name);

        if (found != cache.end())
            return &found->second;

        const auto dir = name.startsWith ("loop_") ? "loops" : "kit";
        const auto file = previewFactoryDir().getChildFile (juce::String (dir) + "/" + name + ".wav");
        juce::MemoryBlock block;

        if (! file.loadFileAsData (block))
            return nullptr;

        return &cache.emplace (name, std::move (block)).first->second;
    }

    Engine::FactorySound previewLookup (const juce::String& name)
    {
        const auto* b = previewBytes (name);
        return b == nullptr ? Engine::FactorySound {} : Engine::FactorySound { b->getData(), b->getSize(), name.startsWith ("loop_") };
    }

    /** The file's own samples as floats, channel 0 and 1 (mono is the same twice), decoded independently of the store. */
    std::array<std::vector<float>, 2> previewReference (const juce::String& name)
    {
        const auto* b = previewBytes (name);
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (std::make_unique<juce::MemoryInputStream> (b->getData(), b->getSize(), false)));
        juce::AudioBuffer<float> buf ((int) juce::jmax (1u, reader->numChannels), (int) reader->lengthInSamples);
        reader->read (&buf, 0, buf.getNumSamples(), 0, true, reader->numChannels > 1);

        std::array<std::vector<float>, 2> out;

        for (int c = 0; c < 2; ++c)
            out[(size_t) c].assign (buf.getReadPointer (juce::jmin (c, buf.getNumChannels() - 1)),
                                    buf.getReadPointer (juce::jmin (c, buf.getNumChannels() - 1)) + buf.getNumSamples());

        return out;
    }

    float previewRaisedCosine (double x)
    {
        return (float) (0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * juce::jlimit (0.0, 1.0, x)));
    }

    /** The player alone, on a store, at fs = the files' rate. */
    struct PlayerRig
    {
        PlayerRig() : player (store) { player.prepare (previewFs, 512); }

        bool load (const juce::String& name)
        {
            const auto* b = previewBytes (name);
            return store.loadPreviewFromMemory (b->getData(), b->getSize(), name).ok;
        }

        /** Left and right, rendered in blocks of `block` (the last one shorter). */
        std::array<std::vector<float>, 2> run (int total, int block = 256)
        {
            std::array<std::vector<float>, 2> out;
            const juce::MidiBuffer none;

            for (int pos = 0; pos < total; pos += block)
            {
                const auto n = juce::jmin (block, total - pos);
                juce::AudioBuffer<float> audio (2, n);
                for (int c = 0; c < 2; ++c)   // garbage in: the player must write every sample, not rely on a cleared buffer
                    for (int i = 0; i < n; ++i)
                        audio.setSample (c, i, 0.77f);
                player.process (audio, none);

                for (int c = 0; c < 2; ++c)
                    out[(size_t) c].insert (out[(size_t) c].end(), audio.getReadPointer (c), audio.getReadPointer (c) + n);
            }

            return out;
        }

        dspcore::SampleStore store;
        dspcore::PreviewPlayer player;
    };

    double previewMaxError (const std::vector<float>& a, const std::vector<float>& b, size_t from, size_t to)
    {
        double worst = 0.0;

        for (auto i = from; i < to; ++i)
            worst = std::max (worst, (double) std::abs (a[i] - b[i]));

        return worst;
    }

    struct EngineRig
    {
        EngineRig()
        {
            juce::MessageManager::getInstance();
            refs = dspcore::addParameters (all);
            engine = std::make_unique<Engine> (refs, false, previewLookup);
            refs.master.limiter->setValueNotifyingHost (0.0f);
            engine->prepare (previewFs, 512);
        }

        std::vector<float> run (int total, const juce::MidiBuffer& midi = {})
        {
            std::vector<float> out;

            for (int pos = 0; pos < total; pos += 256)
            {
                juce::AudioBuffer<float> audio (2, 256);
                audio.clear();
                juce::MidiBuffer chunk;
                chunk.addEvents (midi, pos, 256, -pos);
                engine->process (audio, chunk, nullptr);
                out.insert (out.end(), audio.getReadPointer (0), audio.getReadPointer (0) + 256);
            }

            return out;
        }

        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        dspcore::ParamRefs refs;
        std::unique_ptr<Engine> engine;
    };
}

class PreviewPlayerTests final : public juce::UnitTest
{
public:
    PreviewPlayerTests() : juce::UnitTest ("Preview player", "dsp_unit") {}

    void runTest() override
    {
        const auto kick = previewReference ("kick_deep");

        beginTest ("with fs equal to the file rate, output after the fade-in equals the file within 1e-6");
        {
            PlayerRig rig;
            expect (rig.load ("kick_deep"));
            const auto out = rig.run ((int) kick[0].size() + 2000);
            const auto frames = kick[0].size();
            const auto errL = previewMaxError (out[0], kick[0], fadeN, frames - fadeN);
            const auto errR = previewMaxError (out[1], kick[1], fadeN, frames - fadeN);
            logMessage ("max error vs file between the fade-in and the final fade-out: L " + juce::String (errL, 12) + ", R " + juce::String (errR, 12));
            expectLessThan (errL, 1.0e-6);
            expectLessThan (errR, 1.0e-6);

            PlayerRig odd;   // block-size independence: the same samples in 37-sample blocks
            odd.load ("kick_deep");
            const auto again = odd.run ((int) frames + 2000, 37);
            expectEquals (previewMaxError (again[0], out[0], 0, frames), 0.0);
        }

        beginTest ("start and stop use the 5 ms raised-cosine fade");
        {
            PlayerRig rig;
            rig.load ("kick_deep");
            const auto in = rig.run (2000);

            for (int k = 0; k < fadeN; ++k)   // frame k has gain rc (k / 240): the first is 0, the 240th is the file
            {
                const auto want = kick[0][(size_t) k] * previewRaisedCosine ((double) k / fadeN);
                expectLessThan (std::abs (in[0][(size_t) k] - want), 1.0e-6f);
            }

            expectEquals (in[0][0], 0.0f);

            rig.store.unloadPreview();   // stopAudition
            const auto out = rig.run (1000);

            for (int j = 0; j < fadeN; ++j)   // 240 frames, gain rc ((239 - j) / 240) down to exactly 0, then idle
            {
                const auto want = kick[0][(size_t) (2000 + j)] * previewRaisedCosine ((double) (fadeN - 1 - j) / fadeN);
                expectLessThan (std::abs (out[0][(size_t) j] - want), 1.0e-6f);
            }

            expectEquals (out[0][(size_t) fadeN - 1], 0.0f);
            expectEquals (previewMaxError (out[0], std::vector<float> (out[0].size(), 0.0f), fadeN, out[0].size()), 0.0);
            expect (! rig.player.busy());
        }

        beginTest ("a new sample fades the current one out first");
        {
            const auto hat = previewReference ("hat_closed");
            PlayerRig rig;
            rig.load ("kick_deep");
            rig.run (2000);
            expect (rig.load ("hat_closed"));   // the pointer exchange: a new buffer in the slot
            const auto out = rig.run (fadeN + 400);

            for (int j = 0; j < fadeN; ++j)     // the kick alone, fading out
            {
                const auto want = kick[0][(size_t) (2000 + j)] * previewRaisedCosine ((double) (fadeN - 1 - j) / fadeN);
                expectLessThan (std::abs (out[0][(size_t) j] - want), 1.0e-6f);
            }

            for (int k = 0; k < 400; ++k)       // then the hat alone, fading in from 0
            {
                const auto want = hat[0][(size_t) k] * previewRaisedCosine ((double) k / fadeN);
                expectLessThan (std::abs (out[0][(size_t) (fadeN + k)] - want), 1.0e-6f);
            }
        }

        beginTest ("stops at the end of the sample");
        {
            const auto hat = previewReference ("hat_closed");
            PlayerRig rig;
            rig.load ("hat_closed");
            const auto out = rig.run ((int) hat[0].size() + 3000);
            expect (! rig.player.busy());
            expectLessThan (previewMaxError (out[0], hat[0], fadeN, hat[0].size() - fadeN), 1.0e-6);   // plays through to the last sample

            for (auto i = hat[0].size(); i < out[0].size(); ++i)
                expectEquals (out[0][i], 0.0f);
        }

        beginTest ("the last 5 ms fade out with the raised cosine, so a sample that does not end on silence does not click");
        {
            const auto loop = previewReference ("loop_straight_120");   // ends at L 0.370003, R 0.494775: not silent
            const auto frames = (int) loop[0].size();
            expectGreaterThan (std::abs (loop[0].back()), 0.3f);
            PlayerRig rig;
            rig.load ("loop_straight_120");
            const auto out = rig.run (frames + 2000);

            for (int j = 0; j < fadeN; ++j)   // gain rc ((239 - j) / 240): the fade-out of the stop path, ending at exactly 0
                for (int c = 0; c < 2; ++c)
                    expectLessThan (std::abs (out[(size_t) c][(size_t) (frames - fadeN + j)]
                                              - loop[(size_t) c][(size_t) (frames - fadeN + j)] * previewRaisedCosine ((double) (fadeN - 1 - j) / fadeN)), 1.0e-6f);

            expectLessThan (std::abs (out[0][(size_t) frames - 1]), 1.0e-6f);
            expectLessThan (std::abs (out[1][(size_t) frames - 1]), 1.0e-6f);
            expectLessThan (previewMaxError (out[0], loop[0], fadeN, (size_t) (frames - fadeN)), 1.0e-6);   // untouched before it
            expect (! rig.player.busy());
        }

        beginTest ("idle output is exactly 0, whatever was in the buffer");
        {
            PlayerRig rig;
            const auto out = rig.run (5000);
            expectEquals (previewMaxError (out[0], std::vector<float> (5000, 0.0f), 0, 5000), 0.0);
            expectEquals (previewMaxError (out[1], std::vector<float> (5000, 0.0f), 0, 5000), 0.0);
            expect (! rig.player.busy());
        }

        beginTest ("not counted toward the 26 s limit");
        {
            PlayerRig rig;
            rig.store.setCapEnabled (true);

            for (int pad = 0; pad < 4; ++pad)   // four 5.33 s loops: 21.3 s of the 26 s
            {
                const auto* b = previewBytes ("loop_swung_90");
                expect (rig.store.loadFromMemory (pad, b->getData(), b->getSize(), "loop").ok);
            }

            const auto used = rig.store.secondsUsed();
            expect (! rig.store.loadFromMemory (4, previewBytes ("loop_swung_90")->getData(), previewBytes ("loop_swung_90")->getSize(), "x").ok, "a fifth pad loop is over the limit");
            expect (rig.load ("loop_swung_90"), "the preview of 5.33 s is not (4.67 s left)");
            expectEquals (rig.store.secondsUsed(), used);
        }

        beginTest ("Engine: audition by name, loops included; unknown names refused; loops stay off the pads");
        {
            EngineRig rig;
            expect (rig.engine->audition ("kick_deep"));
            expect (! rig.engine->audition ("no_such_sound"));
            expect (rig.engine->audition ("loop_swung_90"), "a loop auditions");
            expectWithinAbsoluteError (rig.engine->auditionSeconds ("kick_deep"), 0.65, 1.0e-3);
            expectWithinAbsoluteError (rig.engine->auditionSeconds ("loop_swung_90"), 16.0 / 3.0, 1.0e-3);
            expectEquals (rig.engine->auditionSeconds ("no_such_sound"), 0.0);
            expect (! rig.engine->loadFactory (0, "loop_swung_90").ok, "load_sample of a loop onto a pad is still refused");
            expect (rig.engine->loadFactory (0, "kick_deep").ok);
        }

        beginTest ("Engine: the preview reaches the output and the meters, before master volume");
        {
            EngineRig rig;
            rig.run (8192);
            const auto silent = rig.run (2048);
            expectEquals (previewMaxError (silent, std::vector<float> (silent.size(), 0.0f), 0, silent.size()), 0.0);

            expect (rig.engine->audition ("kick_deep"));
            const auto loud = rig.run (6144);
            expect (rig.engine->isAuditioning());
            auto peak = 0.0f;
            for (auto s : loud) peak = std::max (peak, std::abs (s));
            expectGreaterThan (peak, 0.1f);
            expectGreaterThan (rig.engine->analysis().read().peakDb[0], -60.0, "the tap hears it");

            EngineRig quiet;   // the same audition at master volume -20 dB comes out a tenth the size
            quiet.refs.master.volume->setValueNotifyingHost (quiet.refs.master.volume->convertTo0to1 (-20.0f));
            quiet.run (8192);  // let the volume smoother settle first
            quiet.engine->audition ("kick_deep");
            const auto soft = quiet.run (6144);
            auto softPeak = 0.0f;
            for (auto s : soft) softPeak = std::max (softPeak, std::abs (s));
            expectWithinAbsoluteError ((double) (softPeak / peak), 0.1, 0.01);
        }

        beginTest ("Engine: it stops by itself, can be stopped, and MIDI does not touch it");
        {
            EngineRig a, b;
            a.engine->audition ("kick_deep");
            b.engine->audition ("kick_deep");
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::allNotesOff (1), 500);
            midi.addEvent (juce::MidiMessage::allSoundOff (1), 700);
            midi.addEvent (juce::MidiMessage::noteOff (1, 36), 900);
            const auto plain = a.run (4096);
            const auto touched = b.run (4096, midi);
            expectEquals (previewMaxError (plain, touched, 0, plain.size()), 0.0);

            b.engine->stopAudition();
            b.run (2048);
            expect (! b.engine->isAuditioning());

            a.run (60000);   // 0.65 s = 31200 samples: it ended by itself
            expect (! a.engine->isAuditioning());
        }
    }
};

static PreviewPlayerTests previewPlayerTests;
