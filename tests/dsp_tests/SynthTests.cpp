#include <dsp_core/dsp_core.h>

#include <cmath>

namespace
{
    using dspcore::BlepOsc;
    using dspcore::SynthDevice;
    using dspcore::SynthFilter;
    using dspcore::SynthVoice;
    using dspcore::VoiceNote;
    using dspcore::VoicePicker;

    constexpr std::array<double, 4> synthRates { 44100.0, 48000.0, 96000.0, 192000.0 };

    VoiceNote synthSine (int note, int octave = 0, float detune = 0.0f)
    {
        VoiceNote n;
        n.note = note;
        n.wave = { BlepOsc::Wave::sine, BlepOsc::Wave::sine };
        n.octave = { octave, 0 };
        n.detuneCents = { detune, 0.0f };
        n.level = { 1.0f, 0.0f };
        n.attackSeconds = 0.001;
        n.sustain = 1.0f;
        return n;
    }

    std::vector<float> synthRenderVoice (const VoiceNote& n, double fs, int samples)
    {
        SynthVoice v;
        v.prepare (fs);
        v.startNote (n);
        std::vector<float> out;

        for (int i = 0; i < samples; ++i)
            out.push_back (v.process());

        return out;
    }

    /** Mean frequency from linearly interpolated rising zero crossings. */
    double synthCrossingFrequency (const std::vector<float>& y, double fs)
    {
        double first = -1.0, last = 0.0;
        int count = 0;

        for (size_t i = 1; i + 1 < y.size(); ++i)
            if (y[i] < 0.0f && y[i + 1] >= 0.0f)
            {
                last = (double) i + (double) -y[i] / (double) (y[i + 1] - y[i]);
                first = first < 0.0 ? last : first;
                ++count;
            }

        return (count - 1) * fs / (last - first);
    }

    double synthCents (double f, double ref) { return 1200.0 * std::log2 (f / ref); }

    /** Plain-value parameter setter, as the render CLI does it. */
    void synthSet (juce::RangedAudioParameter* p, float plain) { p->setValue (p->convertTo0to1 (plain)); }
}

struct SynthTests final : public juce::UnitTest
{
    SynthTests() : juce::UnitTest ("Synth", "dsp_core") {}

    void runTest() override
    {
        pitchTest();
        runawayTest();
        pickerTest();
        envelopeTest();
        neutralModTest();
        lifecycleTest();
        deviceTest();
        levelRampTest();
        filterTest();
    }

    void pitchTest()
    {
        beginTest ("S1: note 69 sine is 440 Hz, octave -1 is 220 Hz, detune +7 ct is 440 x 2^(7/1200), within 0.1 ct");
        for (const auto fs : synthRates)
        {
            const auto n = (int) fs + 100;
            expectLessThan (std::abs (synthCents (synthCrossingFrequency (synthRenderVoice (synthSine (69), fs, n), fs), 440.0)), 0.1);
            expectLessThan (std::abs (synthCents (synthCrossingFrequency (synthRenderVoice (synthSine (69, -1), fs, n), fs), 220.0)), 0.1);
            expectLessThan (std::abs (synthCents (synthCrossingFrequency (synthRenderVoice (synthSine (69, 0, 7.0f), fs, n), fs),
                                                  440.0 * std::exp2 (7.0 / 1200.0))), 0.1);
        }

        beginTest ("BLEP saw and square are finite and stay within the Gibbs overshoot of one unit");
        for (auto w : { BlepOsc::Wave::saw, BlepOsc::Wave::square })
        {
            BlepOsc o;
            o.setWave (w);
            o.setFrequency (1046.5, 48000.0);
            float peak = 0.0f;

            for (int i = 0; i < 48000; ++i)
            {
                const auto y = o.next();
                expect (std::isfinite (y));
                peak = juce::jmax (peak, std::abs (y));
            }

            expect (peak <= 1.2f);
            expect (peak > 0.9f);
        }

        // The largest double below 8: (x + 8) * 256 rounds to exactly 4096, the table's last entry, so a lookup
        // that also reads the entry after it runs off the 4097-entry table (CI run 1, libstdc++ assertions).
        beginTest ("BLEP residual at the window edges stays inside the table: 0 just inside either edge");
        {
            const auto& table = dspcore::BlepTable::get();
            const auto halfWidth = (double) dspcore::BlepTable::halfWidth;
            const auto right = table.residual (std::nextafter (halfWidth, 0.0));
            const auto left = table.residual (std::nextafter (-halfWidth, 0.0));
            expect (std::isfinite (right) && std::isfinite (left));
            expectWithinAbsoluteError (right, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (left, 0.0f, 1.0e-6f);
        }
    }

    void runawayTest()
    {
        beginTest ("a note above Nyquist (note 127, octave +2, 44.1 kHz) stays finite and bounded");
        for (auto w : { BlepOsc::Wave::saw, BlepOsc::Wave::square, BlepOsc::Wave::sine })
        {
            VoiceNote n = synthSine (127, 2);
            n.wave = { w, w };
            n.level = { 1.0f, 0.0f };

            for (auto x : synthRenderVoice (n, 44100.0, 44100))
                expect (std::isfinite (x) && std::abs (x) <= 2.0f);

            BlepOsc o;
            o.setWave (w);
            o.setFrequency (440.0 * std::exp2 (58.0 / 12.0 + 2.0), 44100.0);

            for (int i = 0; i < 44100; ++i)
            {
                const auto y = o.next();
                expect (std::isfinite (y) && std::abs (y) <= 2.0f);
            }
        }
    }

    void pickerTest()
    {
        beginTest ("VoicePicker: eight note-ons steal nothing, the ninth steals the first note's voice");
        VoicePicker p;
        p.reset();

        for (int i = 0; i < 8; ++i)
        {
            expectEquals (p.noteOn (60 + i), i);
            expect (! p.stoleLast());
        }

        const auto ninth = p.noteOn (80);
        expect (p.stoleLast());
        expectEquals (ninth, 0);
        expectEquals (p.noteOf (0), 80);

        beginTest ("VoicePicker: prefers an idle voice, then the oldest, releasing voices included");
        p.reset();
        for (int i = 0; i < 8; ++i)
            p.noteOn (60 + i);

        expectEquals (p.noteOff (61), 1);
        expectEquals (p.noteOff (61), -1);          // already releasing
        expectEquals (p.noteOff (99), -1);          // never played
        p.voiceFinished (5);
        expectEquals (p.noteOn (90), 5);            // the idle voice, not a steal
        expect (! p.stoleLast());
        expectEquals (p.noteOn (91), 0);            // oldest of all (held), though voice 1 is releasing
        expect (p.stoleLast());
        p.reset();
        for (int i = 0; i < 8; ++i)
            p.noteOn (60 + i);
        p.noteOff (67);
        p.noteOff (60);
        expectEquals (p.noteOn (70), 0);            // a releasing voice is still the oldest
        expect (p.stoleLast());

        beginTest ("VoicePicker: a stolen note has no voice to release; one note pressed twice gets two voices, released oldest first");
        p.reset();
        expectEquals (p.noteOn (60), 0);
        for (int i = 1; i < 8; ++i)
            p.noteOn (60 + i);

        p.noteOn (80);                              // steals voice 0, which held note 60
        expectEquals (p.noteOff (60), -1);
        p.reset();
        expectEquals (p.noteOn (60), 0);
        expectEquals (p.noteOn (60), 1);
        expectEquals (p.noteOff (60), 0);
        expectEquals (p.noteOff (60), 1);
        expectEquals (p.noteOff (60), -1);

        beginTest ("VoicePicker: each voice has a glide slot, untouched in Milestone 6");
        for (int i = 0; i < 8; ++i)
            expect (! p.glide (i).gliding);
    }

    /** Samples counted from note-on, by watching the voice's envelope. */
    void envelopeTest()
    {
        beginTest ("S3: ADSR 480/210/0.7/350 ms segments are round(t fs) +- 1 samples, sustain 0.700 +- 0.001");
        for (const auto fs : synthRates)
        {
            VoiceNote n = synthSine (69);
            n.attackSeconds = 0.48;
            n.decaySeconds = 0.21;
            n.sustain = 0.7f;
            SynthVoice v;
            v.prepare (fs);
            v.startNote (n);

            const auto a = (int) std::llround (0.48 * fs), d = (int) std::llround (0.21 * fs), r = (int) std::llround (0.35 * fs);
            std::vector<float> env;

            for (int i = 0; i < a + d + 2000; ++i)
            {
                v.process();
                env.push_back (v.envelopeLevel());
            }

            const auto attackEnd = (int) (std::find (env.begin(), env.end(), 1.0f) - env.begin()) + 1;
            const auto decayEnd = (int) (std::find (env.begin() + attackEnd, env.end(), 0.7f) - env.begin()) + 1;
            expect (std::abs (attackEnd - a) <= 1, "attack " + juce::String (attackEnd) + " vs " + juce::String (a));
            expect (std::abs (decayEnd - attackEnd - d) <= 1, "decay " + juce::String (decayEnd - attackEnd) + " vs " + juce::String (d));
            expectWithinAbsoluteError (env.back(), 0.7f, 0.001f);

            v.release (0.35);
            int released = 0;

            while (v.active() && released < 3 * r)
            {
                v.process();
                ++released;
            }

            expect (std::abs (released - r) <= 1, "release " + juce::String (released) + " vs " + juce::String (r));
            expect (! v.active());
        }
    }

    void neutralModTest()
    {
        beginTest ("a neutral VoiceMod gives bit-identical output to a voice that never reads it");
        const auto fs = 48000.0;
        VoiceNote n;
        n.note = 64;
        n.wave = { BlepOsc::Wave::saw, BlepOsc::Wave::square };
        n.level = { 0.8f, 0.3f };
        n.detuneCents = { 0.0f, 7.0f };
        n.octave = { 0, -1 };
        n.attackSeconds = 0.01;
        n.decaySeconds = 0.05;
        n.sustain = 0.5f;

        SynthVoice v;
        v.prepare (fs);
        v.setMod ({});
        v.startNote (n);

        // The reference: the same maths written out, with no modulation input anywhere.
        BlepOsc o0, o1;
        o0.setWave (n.wave[0]);
        o1.setWave (n.wave[1]);
        o0.setFrequency (440.0 * std::exp2 ((double) (64 - 69) / 12.0 + 0.0 + (double) 0.0f / 1200.0), fs);
        o1.setFrequency (440.0 * std::exp2 ((double) (64 - 69) / 12.0 + -1.0 + (double) 7.0f / 1200.0), fs);
        dspcore::LinearEnvelope e;
        e.prepare (fs);
        e.noteOn (n.attackSeconds, n.decaySeconds, n.sustain);

        int differing = 0;

        for (int i = 0; i < 4800; ++i)
        {
            float sum = 0.0f;
            sum += o0.next() * n.level[0];
            sum += o1.next() * n.level[1];
            const auto expected = sum * 0.25f * e.next();
            const auto got = v.process();
            differing += std::memcmp (&expected, &got, sizeof (float)) != 0 ? 1 : 0;
        }

        expectEquals (differing, 0);
    }

    void lifecycleTest()
    {
        beginTest ("a voice with sustain 0 stays held and silent; a released voice is freed when its envelope ends");
        {
            VoiceNote n = synthSine (69);
            n.attackSeconds = 0.001;
            n.decaySeconds = 0.002;
            n.sustain = 0.0f;
            SynthVoice v;
            v.prepare (48000.0);
            v.startNote (n);

            for (int i = 0; i < 4800; ++i)
                v.process();

            expect (v.active());
            expectEquals (v.process(), 0.0f);
            v.release (0.01);
            expect (v.active());

            for (int i = 0; i < 480; ++i)
                v.process();

            expect (! v.active());
        }

        beginTest ("a zero-length release stops the voice at once");
        {
            SynthVoice v;
            v.prepare (48000.0);
            v.startNote (synthSine (69));
            v.process();
            v.release (0.0);
            expect (! v.active());
        }

        beginTest ("a note waiting out the steal fade starts with the current smoothed detune, not the one captured");
        {
            SynthVoice v;
            v.prepare (48000.0);
            v.startNote (synthSine (69));

            for (int i = 0; i < 1000; ++i)
                v.process();

            v.startNote (synthSine (69, 0, 0.0f));
            v.setDetune (0, 20.0f);
            std::vector<float> out;

            for (int i = 0; i < 48000 + 200; ++i)
                out.push_back (v.process());

            out.erase (out.begin(), out.begin() + 200);
            expectLessThan (std::abs (synthCents (synthCrossingFrequency (out, 48000.0), 440.0 * std::exp2 (20.0 / 1200.0))), 0.1);
        }

        beginTest ("starting a note on a sounding voice fades it 3 ms, ends at 0, then starts the new note");
        {
            SynthVoice v;
            v.prepare (48000.0);
            v.startNote (synthSine (60));

            float previous = 0.0f;

            for (int i = 0; i < 2000; ++i)
                previous = v.process();

            v.startNote (synthSine (72));
            expect (v.fading());
            expectEquals (v.note(), 60);
            float last = 0.0f, biggestStep = 0.0f;
            int fadeLength = 0;

            while (v.fading() && fadeLength < 1000)
            {
                last = v.process();
                biggestStep = juce::jmax (biggestStep, std::abs (last - previous));
                previous = last;
                ++fadeLength;
            }

            expectEquals (fadeLength, 144);
            expectEquals (last, 0.0f);
            expect (v.active());
            expectEquals (v.note(), 72);
            expectLessThan (biggestStep, 0.01f);
        }
    }

    juce::MidiBuffer noteOn (int sample, int note)
    {
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), sample);
        return m;
    }

    void deviceTest()
    {
        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        const auto refs = dspcore::addParameters (all);
        auto& r = refs.synth[0];
        synthSet (r.osc[0].wave, 2.0f);
        synthSet (r.sustain, 1.0f);
        synthSet (r.attack, 1.0f);
        synthSet (r.release, 20.0f);

        beginTest ("SynthDevice plays a note at its sample offset, silent before it");
        {
            SynthDevice d (r);
            d.prepare (48000.0, 512);
            juce::AudioBuffer<float> a (2, 512);
            d.process (a, noteOn (100, 69));

            for (int i = 0; i < 100; ++i)
                expectEquals (a.getSample (0, i), 0.0f);

            expect (std::abs (a.getSample (0, 140)) > 0.0f);
            expectEquals (a.getSample (0, 140), a.getSample (1, 140));
        }

        beginTest ("an oscillator at its -60 dB floor contributes exactly 0 (bit-identical to an osc1-only voice)");
        {
            SynthDevice d (r);
            d.prepare (48000.0, 512);
            juce::AudioBuffer<float> a (2, 3000);
            d.process (a, noteOn (0, 69));

            VoiceNote n = synthSine (69);
            n.level = { 1.0f, 0.0f };
            SynthVoice v;
            v.prepare (48000.0);
            v.startNote (n);

            int differing = 0;

            for (int i = 0; i < 3000; ++i)
            {
                const auto expected = v.process();
                const auto got = a.getSample (0, i);
                differing += std::memcmp (&expected, &got, sizeof (float)) != 0 ? 1 : 0;
            }

            expectEquals (differing, 0);
        }

        beginTest ("SynthDevice output does not depend on the block size");
        {
            auto render = [&r] (std::vector<int> blocks)
            {
                SynthDevice d (r);
                d.prepare (48000.0, 512);
                std::vector<float> out;
                size_t bi = 0;

                for (int pos = 0; pos < 4000;)
                {
                    const auto len = blocks[bi++ % blocks.size()];
                    juce::AudioBuffer<float> a (2, len);
                    juce::MidiBuffer m;

                    for (auto [at, note] : { std::pair { 37, 60 }, std::pair { 900, 67 }, std::pair { 1500, 72 } })
                        if (at >= pos && at < pos + len)
                            m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), at - pos);

                    d.process (a, m);
                    out.insert (out.end(), a.getReadPointer (0), a.getReadPointer (0) + len);
                    pos += len;
                }

                out.resize (4000);
                return out;
            };

            expect (render ({ 1 }) == render ({ 512 }));
            expect (render ({ 7, 64, 333 }) == render ({ 128 }));
        }

        beginTest ("nine held notes: eight sound, the ninth steals through a fade, voices are freed by note-off");
        {
            SynthDevice d (r);
            d.prepare (48000.0, 512);
            juce::AudioBuffer<float> a (2, 64);
            juce::MidiBuffer m;

            for (int i = 0; i < 8; ++i)
                m.addEvent (juce::MidiMessage::noteOn (1, 60 + i, (juce::uint8) 100), 0);

            d.process (a, m);
            expectEquals (d.numActive(), 8);
            d.process (a, noteOn (0, 80));
            expectEquals (d.numActive(), 8);

            int fading = 0;
            for (int v = 0; v < 8; ++v)
                fading += d.voiceFading (v) ? 1 : 0;

            expectEquals (fading, 1);

            for (int i = 0; i < 4; ++i)
                d.process (a, {});

            expectEquals (d.numActive(), 8);
            juce::MidiBuffer off;

            for (int i = 0; i < 8; ++i)
                off.addEvent (juce::MidiMessage::noteOff (1, i < 7 ? 61 + i : 80), 0);

            d.process (a, off);

            for (int i = 0; i < 20; ++i)
                d.process (a, {});

            expectEquals (d.numActive(), 0);   // note 60 was stolen; the other eight each had a voice
        }
    }

    void levelRampTest()
    {
        beginTest ("osc2 level -60 -> -40 -> -60 dB while a note sounds has no step bigger than the steady sine's own");
        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        const auto refs = dspcore::addParameters (all);
        auto& r = refs.synth[0];
        synthSet (r.osc[0].level, -60.0f);   // osc1 off, so the output is osc2 alone
        synthSet (r.osc[1].wave, 2.0f);
        synthSet (r.osc[1].level, -60.0f);
        synthSet (r.sustain, 1.0f);
        synthSet (r.attack, 1.0f);

        SynthDevice d (r);
        d.prepare (48000.0, 64);
        std::vector<float> out;

        for (int b = 0; b < 140; ++b)
        {
            if (b == 10 || b == 70)
                synthSet (r.osc[1].level, b == 10 ? -40.0f : -60.0f);

            juce::AudioBuffer<float> a (2, 64);
            d.process (a, b == 0 ? noteOn (0, 69) : juce::MidiBuffer());
            out.insert (out.end(), a.getReadPointer (0), a.getReadPointer (0) + 64);
        }

        auto maxStep = [&out] (int from, int to)
        {
            float m = 0.0f;

            for (int i = from + 1; i < to; ++i)
                m = juce::jmax (m, std::abs (out[(size_t) i] - out[(size_t) i - 1]));

            return m;
        };

        const auto steady = maxStep (64 * 35, 64 * 65);            // settled at -40 dB
        const auto ramp = juce::jmax (maxStep (64 * 9, 64 * 30), maxStep (64 * 69, 64 * 95));
        expect (steady > 1.0e-5f);
        expectLessOrEqual (ramp, steady * 1.001f);
        expectEquals (out[64 * 139 + 5], 0.0f);                    // back to exactly 0 once the ramp ends
        expectEquals (out[64 * 5 + 5], 0.0f);                      // and exactly 0 before it starts
    }

    void filterTest()
    {
        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        const auto refs = dspcore::addParameters (all);
        auto& r = refs.synth[0];
        const auto fs = 48000.0;

        auto sineBlock = [fs] (int start, int n)
        {
            juce::AudioBuffer<float> a (2, n);

            for (int i = 0; i < n; ++i)
                for (int c = 0; c < 2; ++c)
                    a.setSample (c, i, 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * (start + i) / fs));

            return a;
        };

        beginTest ("a filter-mode change dips the output to exactly 0 after 5 ms and is back to full by 10 ms");
        {
            synthSet (r.cutoff, 1000.0f);
            SynthFilter f (r);
            f.prepare (fs, 4096);
            auto steady = sineBlock (0, 1024);
            f.process (steady, {});
            const auto n = (int) std::llround (0.005 * fs);
            float before = 0.0f;

            for (int i = 0; i < 1024; ++i)
                before = juce::jmax (before, std::abs (steady.getSample (0, i)));

            synthSet (r.filter, 1.0f);   // band
            auto a = sineBlock (1024, 4096);
            f.process (a, {});
            expectEquals (a.getSample (0, n - 1), 0.0f);

            float nearBottom = 0.0f, later = 0.0f;
            for (int i = n - 8; i < n + 8; ++i)
                nearBottom = juce::jmax (nearBottom, std::abs (a.getSample (0, i)));

            for (int i = 3 * n; i < 4096; ++i)
                later = juce::jmax (later, std::abs (a.getSample (0, i)));

            expectLessThan (nearBottom, 0.05f * before);
            expect (later > 0.1f * before);
            expect (std::abs (a.getSample (0, 5)) > 0.0f || std::abs (a.getSample (0, 6)) > 0.0f);
        }

        beginTest ("synth{d}_level scales the output");
        {
            synthSet (r.filter, 0.0f);
            auto level = [&] (float db)
            {
                synthSet (r.level, db);
                SynthFilter f (r);
                f.prepare (fs, 1024);
                auto a = sineBlock (0, 1024);
                f.process (a, {});
                float peak = 0.0f;

                for (int i = 512; i < 1024; ++i)
                    peak = juce::jmax (peak, std::abs (a.getSample (1, i)));

                return peak;
            };

            expectWithinAbsoluteError (level (-6.0f) / level (0.0f), juce::Decibels::decibelsToGain (-6.0f), 0.002f);
        }
    }
};

static SynthTests synthTests;
