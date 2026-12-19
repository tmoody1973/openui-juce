#include <dsp_core/dsp_core.h>

#include <limits>

// Task 11 (M7 part 2a, S7): the session's short-term loudness over time, kept on the message thread for capture_loudness.
using dspcore::LoudnessHistory;

struct LoudnessHistoryTests : juce::UnitTest
{
    LoudnessHistoryTests() : juce::UnitTest ("LoudnessHistory", "dsp") {}

    void runTest() override
    {
        beginTest ("history keeps the session");
        {
            LoudnessHistory h;

            // Ten minutes of drains every 100 ms (the processor's timer is faster still): one point per second is kept, in time order,
            // each with the value it was given.
            for (int i = 0; i <= 6000; ++i)
                h.add (i * 0.1, -30.0f + (float) (i % 100) * 0.1f);

            const auto points = h.points();
            expectEquals ((int) points.size(), 601);
            expectWithinAbsoluteError (points.front().seconds, 0.0, 1.0e-9);
            expectWithinAbsoluteError (points.back().seconds, 600.0, 1.0e-6);

            for (size_t i = 0; i < points.size(); ++i)
            {
                expectWithinAbsoluteError (points[i].seconds, (double) i, 1.0e-6);
                expectWithinAbsoluteError ((double) points[i].lufs, -30.0 + (double) (i % 10), 1.0e-4);   // the drain at i s: -30 + (10 i % 100) x 0.1
            }

            // Silence (-inf) and NaN are not numbers a chart or JSON can hold: they are skipped, like the meter's loudest moments.
            LoudnessHistory quiet;
            quiet.add (0.0, -std::numeric_limits<float>::infinity());
            quiet.add (1.0, std::numeric_limits<float>::quiet_NaN());
            quiet.add (2.0, -20.0f);
            quiet.add (3.0, -std::numeric_limits<float>::infinity());
            quiet.add (4.0, -21.0f);
            const auto kept = quiet.points();
            expectEquals ((int) kept.size(), 2);
            expectWithinAbsoluteError (kept[0].seconds, 2.0, 1.0e-9);
            expectWithinAbsoluteError (kept[1].seconds, 4.0, 1.0e-9);

            // A long session stays bounded: past one hour the oldest points go, the newest stay.
            LoudnessHistory longRun;

            for (int s = 0; s < 2 * 3600; ++s)
                longRun.add ((double) s, -23.0f);

            const auto last = longRun.points();
            expectEquals ((int) last.size(), LoudnessHistory::capacity);
            expectWithinAbsoluteError (last.back().seconds, 2.0 * 3600.0 - 1.0, 1.0e-9);
            expectWithinAbsoluteError (last.front().seconds, 3600.0, 1.0e-9);
        }

        beginTest ("loudest returns the top n in time order");
        {
            LoudnessHistory h;
            const float values[] = { -30, -12, -13, -28, -20, -29, -30, -14, -31, -15, -30, -30 };   // one per second, from t = 0

            for (int s = 0; s < (int) std::size (values); ++s)
                h.add ((double) s, values[s]);

            // Spec 3.6: peaks at least 3 s apart. -12 at 1 s, then -13 (2 s) is too close; -14 at 7 s; -15 at 9 s is too close to 7 s;
            // -20 at 4 s is the third.
            const auto top = h.loudest (3);
            expectEquals ((int) top.size(), 3);

            if (top.size() == 3)
            {
                expectWithinAbsoluteError (top[0].seconds, 1.0, 1.0e-9);
                expectWithinAbsoluteError ((double) top[0].lufs, -12.0, 1.0e-9);
                expectWithinAbsoluteError (top[1].seconds, 4.0, 1.0e-9);
                expectWithinAbsoluteError ((double) top[1].lufs, -20.0, 1.0e-9);
                expectWithinAbsoluteError (top[2].seconds, 7.0, 1.0e-9);
                expectWithinAbsoluteError ((double) top[2].lufs, -14.0, 1.0e-9);
            }

            expect (h.loudest (0).empty(), "n = 0 is empty");
            expect (LoudnessHistory().loudest (5).empty(), "an empty history has no loudest moments");
            expectEquals ((int) h.loudest (100).size(), 4, "every 3 s-apart peak there is: 1, 4, 7 and 10 s");
        }
    }
};

static LoudnessHistoryTests loudnessHistoryTests;
