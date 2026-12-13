#include <dsp_core/dsp_core.h>

#include <cmath>

namespace
{
    using dspcore::SampleBuffer;
    using dspcore::SampleStore;

    /** A 32-bit float WAV in memory: `frames` frames of `value (channel, frame)` at `rate`. */
    template <typename F>
    juce::MemoryBlock padStoreWav (int frames, double rate, int channels, F value)
    {
        juce::AudioBuffer<float> buf (channels, frames);

        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < frames; ++i)
                buf.setSample (c, i, value (c, i));

        juce::MemoryBlock block;
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream> (block, false);
            auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                           .withSampleRate (rate)
                                                           .withNumChannels (channels)
                                                           .withBitsPerSample (32)
                                                           .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
            writer->writeFromAudioSampleBuffer (buf, 0, frames);
        }
        return block;
    }

    juce::MemoryBlock padStoreQuiet (double seconds, double rate = 8000.0)
    {
        return padStoreWav ((int) std::lround (seconds * rate), rate, 1, [] (int, int i) { return 0.1f * (float) ((i % 5) - 2); });
    }

    dspcore::LoadResult padStoreLoad (SampleStore& s, int pad, const juce::MemoryBlock& wav, const char* name = "x.wav")
    {
        return s.loadFromMemory (pad, wav.getData(), wav.getSize(), name);
    }
}

struct PadStoreTests final : public juce::UnitTest
{
    PadStoreTests() : juce::UnitTest ("Pad store", "dsp_core") {}

    void runTest() override
    {
        lofiStages();
        loading();
        capRules();
        reclamation();
    }

    void lofiStages()
    {
        beginTest ("quantise12 is 12-bit signed with step 2^-11 and clips");
        expectEquals (dspcore::quantise12 (1.0f), 2047.0f / 2048.0f);
        expectEquals (dspcore::quantise12 (-2.0f), -1.0f);
        expectEquals (dspcore::quantise12 (0.0f), 0.0f);

        beginTest ("quantise12 rounds to nearest, half away from zero (not floor or truncate)");
        expectEquals (dspcore::quantise12 (0.6f / 2048.0f), 1.0f / 2048.0f);
        expectEquals (dspcore::quantise12 (0.4f / 2048.0f), 0.0f);
        expectEquals (dspcore::quantise12 (-0.6f / 2048.0f), -1.0f / 2048.0f);
        expectEquals (dspcore::quantise12 (-1.0f), -1.0f);
        expectEquals (dspcore::quantise12 (2047.4f / 2048.0f), 2047.0f / 2048.0f);

        const auto scaled = dspcore::quantise12 (0.3f) * 2048.0f;
        expectEquals (scaled, std::round (scaled));

        beginTest ("RateHold holds 26,040 Hz: runs are floor or ceil of fs/26040");
        dspcore::RateHold hold;
        hold.prepare (48000.0);
        int runLength = 0, shortest = 1000, longest = 0, runs = 0;
        float last = -99.0f;

        for (int i = 0; i < 48000; ++i)
        {
            const auto y = hold.process ((float) i);

            if (juce::exactlyEqual (y, last))
                ++runLength;
            else
            {
                if (runLength > 0) { shortest = juce::jmin (shortest, runLength); longest = juce::jmax (longest, runLength); }
                runLength = 1;
                last = y;
                ++runs;
            }
        }

        expectEquals (shortest, 1);
        expectEquals (longest, 2);
        expectWithinAbsoluteError ((double) runs, 26040.0, 2.0);
    }

    void loading()
    {
        beginTest ("a loaded sample is stereo and peak-normalised to -6 dBFS");
        {
            SampleStore store;
            expect (padStoreLoad (store, 3, padStoreWav (400, 22050.0, 1, [] (int, int i) { return 0.3f * (float) ((i % 7) - 3) / 3.0f; })).ok);
            const auto* b = store.current (3);
            expect (b != nullptr);

            if (b != nullptr)
            {
                expectEquals (b->audio.getNumChannels(), 2);
                expectEquals (b->audio.getNumSamples(), 400);
                expectEquals (b->fileRate, 22050.0);
                expectWithinAbsoluteError (b->audio.getMagnitude (0, 400), 0.5012f, 1.0e-4f);
                expect (std::equal (b->audio.getReadPointer (0), b->audio.getReadPointer (0) + 400, b->audio.getReadPointer (1)));
            }
        }

        beginTest ("a silent file stays silent and finite");
        {
            SampleStore store;
            expect (padStoreLoad (store, 0, padStoreWav (100, 8000.0, 2, [] (int, int) { return 0.0f; })).ok);
            expectEquals (store.current (0)->audio.getMagnitude (0, 100), 0.0f);
        }

        beginTest ("a zero-frame file is refused as empty");
        {
            SampleStore store;
            const auto r = padStoreLoad (store, 0, padStoreWav (0, 8000.0, 1, [] (int, int) { return 0.0f; }));
            expect (! r.ok);
            expectEquals (r.reason, juce::String ("empty"));
            expect (store.current (0) == nullptr);
        }

        beginTest ("a text file renamed .wav is unreadable and the old sample stays");
        {
            SampleStore store;
            expect (padStoreLoad (store, 5, padStoreQuiet (0.5)).ok);
            const auto* before = store.current (5);

            const juce::TemporaryFile temp (".wav");
            temp.getFile().replaceWithText ("this is not audio, just words");
            const auto r = store.load (5, temp.getFile());
            expect (! r.ok);
            expectEquals (r.reason, juce::String ("unreadable"));
            expect (store.current (5) == before);
            expect (before != nullptr);

            const char garbage[] = "RIFFnope";
            expectEquals (store.loadFromMemory (5, garbage, sizeof garbage, "g").reason, juce::String ("unreadable"));
        }

        beginTest ("a file over 60 s is refused whether the limit is on or off");
        {
            SampleStore store;
            const auto wav = padStoreQuiet (61.0);

            for (const bool cap : { false, true })
            {
                store.setCapEnabled (cap);
                const auto r = padStoreLoad (store, 0, wav);
                expect (! r.ok);
                expectEquals (r.reason, juce::String ("too long (max 60 s)"));
                expectWithinAbsoluteError (r.neededSeconds, 61.0, 1.0e-6);
            }

            expect (store.current (0) == nullptr);
        }

        beginTest ("a header that lies about its rate or length is unreadable, with no big allocation");
        {
            SampleStore store;
            expect (padStoreLoad (store, 2, padStoreQuiet (0.5)).ok);
            const auto* before = store.current (2);

            for (const uint32_t rate : { 1000000000u, 100u })
            {
                juce::MemoryBlock wav;
                juce::MemoryOutputStream o (wav, false);
                auto u32 = [&o] (uint32_t v) { o.writeInt ((int) v); };
                auto u16 = [&o] (uint16_t v) { o.writeShort ((short) v); };
                o.write ("RIFF", 4); u32 (36 + 40); o.write ("WAVEfmt ", 8); u32 (16);
                u16 (3); u16 (1); u32 (rate); u32 (rate * 4); u16 (4); u16 (32);
                o.write ("data", 4); u32 (40);
                for (int i = 0; i < 10; ++i) o.writeFloat (0.5f);
                o.flush();

                const auto r = padStoreLoad (store, 2, wav);
                expect (! r.ok);
                expectEquals (r.reason, juce::String ("unreadable"));
                expect (store.current (2) == before);
            }
        }

        beginTest ("a file over 60 s is \"too long\" at any valid rate, refused before decoding");
        {
            // JUCE's WAV reader already rejects a data chunk longer than the stream, so these are 8-bit
            // files with real (zero) data: 10 minutes at 48 kHz (28.8 M frames) and 61 s at 384 kHz.
            SampleStore store;

            struct Case { uint32_t rate; uint32_t frames; };

            for (const auto c : { Case { 48000u, 28800000u }, Case { 384000u, 23424000u } })
            {
                juce::MemoryBlock wav;
                {
                    juce::MemoryOutputStream o (wav, false);
                    auto u32 = [&o] (uint32_t v) { o.writeInt ((int) v); };
                    auto u16 = [&o] (uint16_t v) { o.writeShort ((short) v); };
                    o.write ("RIFF", 4); u32 (36 + c.frames); o.write ("WAVEfmt ", 8); u32 (16);
                    u16 (1); u16 (1); u32 (c.rate); u32 (c.rate); u16 (1); u16 (8);
                    o.write ("data", 4); u32 (c.frames);
                }
                wav.setSize (44 + c.frames, true);

                const auto r = padStoreLoad (store, 2, wav);
                expect (! r.ok);
                expectEquals (r.reason, juce::String ("too long (max 60 s)"));
                expect (store.current (2) == nullptr);
            }
        }

        beginTest ("used seconds are frames over the file's own rate");
        {
            SampleStore store;
            expect (padStoreLoad (store, 0, padStoreQuiet (2.0, 8000.0)).ok);
            expect (padStoreLoad (store, 1, padStoreQuiet (1.0, 44100.0)).ok);
            expectWithinAbsoluteError (store.secondsUsed(), 3.0, 1.0e-9);
            expectWithinAbsoluteError (store.secondsLeft(), 23.0, 1.0e-9);
        }
    }

    void capRules()
    {
        beginTest ("P12: with the limit on, 25.9 s then 0.2 s refuses the second with 0.1 s left");
        {
            SampleStore store;
            store.setCapEnabled (true);
            expect (padStoreLoad (store, 0, padStoreQuiet (25.9)).ok);
            const auto r = padStoreLoad (store, 1, padStoreQuiet (0.2));
            expect (! r.ok);
            expectEquals (r.reason, juce::String ("over the 26 s limit"));
            expectWithinAbsoluteError (r.remainingSeconds, 0.1, 0.05);
            expectWithinAbsoluteError (r.neededSeconds, 0.2, 1.0e-9);
            expect (store.current (1) == nullptr);
        }

        beginTest ("with the limit off the same pair is accepted");
        {
            SampleStore store;
            expect (padStoreLoad (store, 0, padStoreQuiet (25.9)).ok);
            expect (padStoreLoad (store, 1, padStoreQuiet (0.2)).ok);
            expectEquals (store.secondsLeft(), 0.0);
        }

        beginTest ("replacing a pad counts only what the other pads use");
        {
            SampleStore store;
            store.setCapEnabled (true);
            expect (padStoreLoad (store, 0, padStoreQuiet (20.0)).ok);
            expect (padStoreLoad (store, 0, padStoreQuiet (25.0)).ok);
            expect (! padStoreLoad (store, 1, padStoreQuiet (2.0)).ok);
        }

        beginTest ("switching the limit on never unloads; seconds left shows 0");
        {
            SampleStore store;
            expect (padStoreLoad (store, 0, padStoreQuiet (30.0)).ok);
            const auto* before = store.current (0);
            store.setCapEnabled (true);
            expect (store.current (0) == before && before != nullptr);
            expectEquals (store.secondsLeft(), 0.0);
            expectWithinAbsoluteError (store.secondsUsed(), 30.0, 1.0e-9);
            expectEquals (padStoreLoad (store, 1, padStoreQuiet (0.1)).remainingSeconds, 0.0);
        }
    }

    int live() const { return SampleBuffer::live().load(); }

    void reclamation()
    {
        beginTest ("a retired buffer a voice is still playing is not freed");
        {
            const auto baseline = live();
            SampleStore store;
            store.setAudioActive (true);
            expect (padStoreLoad (store, 0, padStoreQuiet (0.5)).ok);
            const auto* old = store.current (0);
            store.setReader (0, old);

            expect (padStoreLoad (store, 0, padStoreQuiet (0.5)).ok);
            expect (store.current (0) != old);
            expectEquals (live(), baseline + 2);

            for (int i = 0; i < 3; ++i)
                store.audioBlockDone();

            store.collectGarbage();
            expectEquals (live(), baseline + 2);

            store.setReader (0, nullptr);
            store.audioBlockDone();
            store.audioBlockDone();
            store.collectGarbage();
            expectEquals (live(), baseline + 1);
        }

        beginTest ("without a reader a retired buffer waits two blocks");
        {
            const auto baseline = live();
            SampleStore store;
            store.setAudioActive (true);
            expect (padStoreLoad (store, 0, padStoreQuiet (0.1)).ok);
            expect (padStoreLoad (store, 0, padStoreQuiet (0.1)).ok);
            store.collectGarbage();
            expectEquals (live(), baseline + 2);
            store.audioBlockDone();
            store.collectGarbage();
            expectEquals (live(), baseline + 2);
            store.audioBlockDone();
            store.collectGarbage();
            expectEquals (live(), baseline + 1);
        }

        beginTest ("more retirements than the FIFO holds are all kept, then all freed");
        {
            const auto baseline = live();
            {
                SampleStore store;
                store.setAudioActive (true);
                const auto wav = padStoreQuiet (0.05);

                for (int i = 0; i < 150; ++i)
                    expect (padStoreLoad (store, 0, wav).ok);

                expectEquals (live(), baseline + 150);
                store.audioBlockDone();
                store.audioBlockDone();
                store.collectGarbage();
                expectEquals (live(), baseline + 1);
            }
            expectEquals (live(), baseline);
        }

        beginTest ("invalid pad and reader indices are ignored");
        {
            SampleStore store;
            expectEquals (padStoreLoad (store, 16, padStoreQuiet (0.1)).reason, juce::String ("no such pad"));
            expect (store.current (-1) == nullptr && store.current (16) == nullptr);
            store.setReader (-1, nullptr);
            store.setReader (SampleStore::kMaxReaders, nullptr);
        }
    }
};

static PadStoreTests padStoreTests;
