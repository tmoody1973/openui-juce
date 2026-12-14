#include <dsp_core/dsp_core.h>

#include <cmath>

namespace
{
    using dspcore::PadsDevice;
    using dspcore::SampleBuffer;
    using dspcore::SampleStore;

    constexpr double padVoiceFs = 48000.0;

    template <typename F>
    juce::MemoryBlock padVoiceWav (int frames, double rate, F value)
    {
        juce::AudioBuffer<float> buf (1, frames);

        for (int i = 0; i < frames; ++i)
            buf.setSample (0, i, value (i));

        juce::MemoryBlock block;
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream> (block, false);
            auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                           .withSampleRate (rate)
                                                           .withNumChannels (1)
                                                           .withBitsPerSample (32)
                                                           .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
            writer->writeFromAudioSampleBuffer (buf, 0, frames);
        }
        return block;
    }

    juce::MemoryBlock padVoiceDc (double seconds, float level = 0.5f)
    {
        return padVoiceWav ((int) (seconds * padVoiceFs), padVoiceFs, [level] (int) { return level; });
    }

    /** Parameters, store and a prepared pads device, with helpers to run blocks. */
    struct PadVoiceRig
    {
        PadVoiceRig()
        {
            refs = dspcore::addParameters (all);
            store.setAudioActive (true);
            device = std::make_unique<PadsDevice> (refs.pads, refs.pad, refs.seq, store);
            device->prepare (padVoiceFs, 512);
            device->reset();
        }

        void set (juce::AudioParameterFloat* p, float plain) { p->setValueNotifyingHost (p->convertTo0to1 (plain)); }

        void load (int pad, const juce::MemoryBlock& wav) { store.loadFromMemory (pad, wav.getData(), wav.getSize(), "t.wav"); }

        /** Renders n samples (blocks of at most 512) and returns channel `ch`. */
        std::vector<float> run (int n, int ch = 0, const juce::MidiBuffer& midi = {})
        {
            std::vector<float> out;

            while ((int) out.size() < n)
            {
                const auto len = juce::jmin (512, n - (int) out.size());
                juce::AudioBuffer<float> b (2, len);
                b.clear();
                device->process (b, out.empty() ? midi : juce::MidiBuffer());
                out.insert (out.end(), b.getReadPointer (ch), b.getReadPointer (ch) + len);
            }

            return out;
        }

        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        dspcore::ParamRefs refs;
        SampleStore store;
        std::unique_ptr<PadsDevice> device;
    };

    float padVoiceMean (const std::vector<float>& v, int from, int to)
    {
        double sum = 0.0;

        for (int i = from; i < to; ++i)
            sum += v[(size_t) i];

        return (float) (sum / (to - from));
    }

    double padVoiceDb (double ratio) { return 20.0 * std::log10 (ratio); }
}

struct PadVoiceTests final : public juce::UnitTest
{
    PadVoiceTests() : juce::UnitTest ("Pad voice", "dsp_core") {}

    void runTest() override
    {
        velocity();
        pan();
        stealing();
        sampleSwap();
        choke();
        reclamationWhileStopped();
        sampleEndFade();
    }

    /** Spec Amendment 12: a voice that reaches the end of its sample before its envelope ends fades out over the
        last 5 ms (240 samples at 48 kHz), raised cosine, instead of stopping at full level. G7's 440 Hz sine at
        -6 dBFS (10 s), started at 98.7 %: the pad plays the last 130 ms and the file ends mid-cycle. */
    void sampleEndFade()
    {
        beginTest ("sample end: the last 5 ms fade out with a raised cosine, no step at the end (Amendment 12)");
        {
            PadVoiceRig rig;
            const auto amp = std::pow (10.0, -6.0 / 20.0);
            rig.load (0, padVoiceWav ((int) (10 * padVoiceFs), padVoiceFs, [amp] (int i)
                                      { return (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / padVoiceFs)); }));
            rig.set (rig.refs.pad[0].start, 98.7f);
            rig.device->trigger (0, 127);
            const auto y = rig.run (12000);

            int end = 0;   // one past the last sample the voice wrote
            for (int i = 0; i < (int) y.size(); ++i)
                if (y[(size_t) i] != 0.0f)
                    end = i + 1;

            auto peak = [&y] (int from, int to)
            {
                float m = 0.0f;
                for (int i = juce::jmax (0, from); i < to; ++i)
                    m = juce::jmax (m, std::abs (y[(size_t) i]));
                return m;
            };

            const auto fadeLen = (int) std::lround (dspcore::PadVoice::releaseSeconds * padVoiceFs);   // 240
            const auto full = peak (end - 3 * fadeLen, end - 2 * fadeLen);
            expect (end > 4 * fadeLen && end < 7000, "the voice played the sample's last 130 ms, then stopped");
            expect (full > 0.1f, "full level before the fade");
            expectWithinAbsoluteError (peak (end - 2 * fadeLen, end - fadeLen) / full, 1.0f, 0.02f);   // fade not started
            expectLessThan (std::abs (y[(size_t) end - 1]) / full, 1.0e-3f);                         // ends at ~0, no step
            expectLessThan (peak (end - fadeLen / 10, end) / full, 0.03f);   // raised cosine: last 10 % below 2.5 %
            expectGreaterThan (peak (end - fadeLen / 2 - 20, end - fadeLen / 2 + 20) / full, 0.4f);   // ~50 % at mid-fade
        }
    }

    void velocity()
    {
        beginTest ("velocity gain: 127 is 0 dB, 64 is -17.86 dB (spec decision 13)");
        {
            auto level = [] (int vel)
            {
                PadVoiceRig rig;
                rig.load (0, padVoiceDc (1.0));
                rig.device->trigger (0, vel);
                return padVoiceMean (rig.run (9000), 6000, 9000);
            };

            const auto full = level (127), half = level (64);
            expect (full > 0.1f);
            expectWithinAbsoluteError (padVoiceDb (half / full), -17.86, 0.01);
        }
    }

    void pan()
    {
        beginTest ("pan: centre is -3.01 dB, hard left silences the right channel");
        {
            auto levels = [] (float pan)
            {
                std::array<float, 2> l {};

                for (int ch = 0; ch < 2; ++ch)
                {
                    PadVoiceRig rig;
                    rig.load (0, padVoiceDc (1.0));
                    rig.set (rig.refs.pad[0].pan, pan);
                    rig.device->trigger (0, 127);
                    l[(size_t) ch] = padVoiceMean (rig.run (9000, ch), 6000, 9000);
                }

                return l;
            };

            const auto centre = levels (0.0f), left = levels (-1.0f);
            expectWithinAbsoluteError (padVoiceDb (centre[0] / left[0]), -3.01, 0.01);
            expect (padVoiceDb (std::abs (left[1]) / left[0] + 1.0e-30) <= -120.0);
        }
    }

    void stealing()
    {
        beginTest ("a third hit steals the OLDEST voice: two voices left at 144 samples (3 ms), the stolen one fades linearly");
        {
            auto single = [] (int vel)
            {
                PadVoiceRig rig;
                rig.load (0, padVoiceDc (2.0));
                rig.device->trigger (0, vel);
                return padVoiceMean (rig.run (9000), 6000, 9000);
            };

            const auto g127 = single (127), g100 = single (100), g64 = single (64);

            PadVoiceRig rig;
            rig.load (0, padVoiceDc (2.0));
            rig.device->trigger (0, 127);   // oldest
            rig.run (4800);
            rig.device->trigger (0, 100);
            const auto steady = rig.run (4800);
            expectEquals (rig.device->numActive (0), 2);
            expectWithinAbsoluteError (padVoiceMean (steady, 3000, 4800), g127 + g100, (g127 + g100) * 0.01f);

            rig.device->trigger (0, 64);
            expectEquals (rig.device->numActive (0), 3);   // the new one plus the stolen one, fading
            auto fade = rig.run (143);
            expectEquals (rig.device->numActive (0), 3);   // still fading one sample before 3 ms
            const auto last = rig.run (1);
            fade.insert (fade.end(), last.begin(), last.end());
            expectEquals (rig.device->numActive (0), 2);   // 144 samples = 3 ms at 48 kHz
            const auto tail = rig.run (200);
            fade.insert (fade.end(), tail.begin(), tail.end());

            // The oldest (127) faded out and the 100 and 64 remain; stealing the newest would leave 127 + 64.
            expectWithinAbsoluteError (padVoiceMean (fade, 300, 340), g100 + g64, (g100 + g64) * 0.02f);
            const auto expected = -g127 / 144.0f;
            const auto slope = (fade[110] - fade[30]) / 80.0f;   // the new voice's own step has rung out by sample 30
            expectWithinAbsoluteError (slope, expected, std::abs (expected) * 0.02f);
            const auto bend = std::abs ((fade[100] - fade[60]) - (fade[60] - fade[20]));
            expect (bend < std::abs (expected) * 0.5f);
        }

        beginTest ("a stolen voice keeps its sample named for the whole fade (no use-after-free)");
        {
            PadVoiceRig rig;
            rig.load (0, padVoiceDc (2.0));
            const auto baseline = SampleBuffer::live().load();   // A
            rig.device->trigger (0, 127);                        // voice 0 reads A
            rig.load (0, padVoiceDc (2.0));                      // B; A is retired
            expectEquals (SampleBuffer::live().load(), baseline + 1);
            rig.run (512 * 3);
            rig.device->trigger (0, 127);                        // voice 1 reads B
            rig.run (512);
            rig.device->trigger (0, 127);                        // steals voice 0, which is the only reader of A
            rig.store.collectGarbage();
            expectEquals (SampleBuffer::live().load(), baseline + 1);   // A still alive while it fades
            rig.run (100);                                              // 100 of the 144 fade samples
            rig.store.collectGarbage();
            expectEquals (SampleBuffer::live().load(), baseline + 1);
            rig.run (512);                                              // the fade ends in this block
            rig.store.collectGarbage();
            expectEquals (SampleBuffer::live().load(), baseline);       // now freed
        }
    }

    void sampleSwap()
    {
        beginTest ("a sample published while a voice sounds: the voice keeps its buffer, a new hit reads the new one");
        {
            PadVoiceRig rig;
            rig.load (0, padVoiceDc (2.0));
            const auto* a = rig.store.current (0);
            rig.device->trigger (0, 127);
            const auto before = rig.run (4800);
            expect (rig.device->voiceBuffer (0, 0) == a);

            // B has the same peak after normalisation but is half as loud in its first half.
            rig.load (0, padVoiceWav (96000, padVoiceFs, [] (int i) { return i < 48000 ? 0.25f : 0.5f; }));
            const auto* b = rig.store.current (0);
            expect (b != a);
            const auto after = rig.run (2400);
            expect (rig.device->voiceBuffer (0, 0) == a);
            double worst = 0.0;

            for (size_t i = 1; i < after.size(); ++i)
                worst = juce::jmax (worst, (double) std::abs (after[i] - after[i - 1]));

            expect (worst < 1.0e-6);
            expectWithinAbsoluteError (padVoiceMean (after, 0, 2400), padVoiceMean (before, 3000, 4800), 1.0e-5f);

            rig.device->trigger (0, 127);
            expect (rig.device->voiceBuffer (0, 0) == a && rig.device->voiceBuffer (0, 1) == b);
            const auto hit = rig.run (4800);
            const auto lvl = padVoiceMean (after, 0, 2400);
            expectWithinAbsoluteError (padVoiceMean (hit, 3000, 4800), lvl * 1.5f, lvl * 0.02f);
        }
    }

    void choke()
    {
        beginTest ("chokeGroup all 0: hitting pad 2 never releases pad 1");
        {
            PadVoiceRig rig;
            rig.load (0, padVoiceDc (1.0));
            rig.load (1, padVoiceDc (1.0));

            for (auto g : rig.device->chokeGroup)
                expectEquals (g, 0);

            rig.device->trigger (0, 127);
            rig.run (2400);
            rig.device->trigger (1, 127);
            rig.run (2400);
            expect (! rig.device->anyReleasing (0));
            expectEquals (rig.device->numActive (0), 1);
        }

        beginTest ("choke hook: a shared non-zero group releases the other pad");
        {
            PadVoiceRig rig;
            rig.load (0, padVoiceDc (1.0));
            rig.load (1, padVoiceDc (1.0));
            rig.device->chokeGroup[0] = rig.device->chokeGroup[1] = 7;
            rig.device->trigger (0, 127);
            rig.run (2400);
            rig.device->trigger (1, 127);
            expect (rig.device->anyReleasing (0));
            expect (! rig.device->anyReleasing (1));
            rig.run (480);   // 5 ms release is 240 samples
            expectEquals (rig.device->numActive (0), 0);
        }
    }

    void reclamationWhileStopped()
    {
        beginTest ("stopped store frees a retired buffer with no blocks run, but never one a reader names");
        {
            SampleStore store;
            const auto wav = padVoiceDc (0.2);
            const auto baseline = SampleBuffer::live().load();
            expect (store.loadFromMemory (0, wav.getData(), wav.getSize(), "a").ok);
            expect (store.loadFromMemory (0, wav.getData(), wav.getSize(), "b").ok);
            expectEquals (SampleBuffer::live().load(), baseline + 2);
            store.collectGarbage();
            expectEquals (SampleBuffer::live().load(), baseline + 1);

            const auto* held = store.current (0);
            store.setReader (3, held);
            expect (store.loadFromMemory (0, wav.getData(), wav.getSize(), "c").ok);
            store.collectGarbage();
            expectEquals (SampleBuffer::live().load(), baseline + 2);   // held is kept
            store.setReader (3, nullptr);
            store.collectGarbage();
            expectEquals (SampleBuffer::live().load(), baseline + 1);
        }

        beginTest ("an active store still waits for two blocks");
        {
            SampleStore store;
            store.setAudioActive (true);
            const auto wav = padVoiceDc (0.2);
            const auto baseline = SampleBuffer::live().load();
            store.loadFromMemory (0, wav.getData(), wav.getSize(), "a");
            store.loadFromMemory (0, wav.getData(), wav.getSize(), "b");
            store.collectGarbage();
            expectEquals (SampleBuffer::live().load(), baseline + 2);
        }
    }
};

static PadVoiceTests padVoiceTests;
