#include <dsp_core/dsp_core.h>

#include <cmath>

struct LinearEnvelopeTests final : public juce::UnitTest
{
    LinearEnvelopeTests() : juce::UnitTest ("Linear envelope", "dsp_core") {}

    static constexpr std::array<double, 4> rates { 44100.0, 48000.0, 96000.0, 192000.0 };

    void runTest() override
    {
        beginTest ("attack, decay and sustain segments are exactly round(t fs) samples at every rate");
        for (const auto fs : rates)
        {
            dspcore::LinearEnvelope e;
            e.prepare (fs);
            e.noteOn (0.1, 0.5, 0.25f);
            const auto a = (int) std::llround (0.1 * fs), d = (int) std::llround (0.5 * fs);

            std::vector<float> v;

            for (int i = 0; i < a + d + 50; ++i)
                v.push_back (e.next());

            expectEquals (v[(size_t) a - 1], 1.0f);                  // the last attack sample is full level
            expect (v[(size_t) a - 2] < 1.0f);
            expectEquals (v[(size_t) a], 1.0f - 0.75f / (float) d);   // first decay sample
            expectEquals (v[(size_t) (a + d - 1)], 0.25f);           // the last decay sample is the sustain level
            expect (v[(size_t) (a + d - 2)] > 0.25f);
            expectEquals (v[(size_t) (a + d)], 0.25f);
            expectEquals (v[(size_t) (a + d + 49)], 0.25f);
            expectWithinAbsoluteError (v[(size_t) (a / 2)], (float) (a / 2 + 1) / (float) a, 1.0e-6f);   // straight line
        }

        beginTest ("decay to sustain 0 ends at exactly 0 after round(t fs) samples (no accumulated drift)");
        for (const auto fs : rates)
        {
            dspcore::LinearEnvelope e;
            e.prepare (fs);
            e.noteOn (0.0, 0.5, 0.0f);
            const auto d = (int) std::llround (0.5 * fs);
            float last = 1.0f, beforeLast = 1.0f;

            for (int i = 0; i < d; ++i)
            {
                beforeLast = last;
                last = e.next();
            }

            expectEquals (last, 0.0f);
            expect (beforeLast > 0.0f);
            expectEquals (e.next(), 0.0f);
        }

        beginTest ("sustain 1 means no decay at all");
        {
            dspcore::LinearEnvelope e;
            e.prepare (48000.0);
            e.noteOn (0.01, 10.0, 1.0f);

            for (int i = 0; i < 480; ++i)
                e.next();

            for (int i = 0; i < 1000; ++i)
                expectEquals (e.next(), 1.0f);
        }

        beginTest ("release runs from the current level to 0 over round(t fs) samples, also from mid-attack");
        for (const auto fs : rates)
        {
            dspcore::LinearEnvelope e;
            e.prepare (fs);
            e.noteOn (0.1, 0.5, 0.5f);
            const auto a = (int) std::llround (0.1 * fs), r = (int) std::llround (0.005 * fs);
            float level = 0.0f;

            for (int i = 0; i < a / 2; ++i)
                level = e.next();

            e.noteOff (0.005);
            expect (e.releasing());

            for (int k = 0; k < r; ++k)
            {
                const auto v = e.next();
                expectWithinAbsoluteError (v, level * (1.0f - (float) (k + 1) / (float) r), 1.0e-6f);
                expect (e.active() == (k < r - 1));
            }

            expectEquals (e.next(), 0.0f);
        }

        beginTest ("zero-length release stops at once; idle stays 0");
        {
            dspcore::LinearEnvelope e;
            e.prepare (48000.0);
            expectEquals (e.next(), 0.0f);
            e.noteOn (0.0, 0.01, 0.5f);
            e.noteOff (0.0);
            expect (! e.active());
        }
    }
};

static LinearEnvelopeTests linearEnvelopeTests;
