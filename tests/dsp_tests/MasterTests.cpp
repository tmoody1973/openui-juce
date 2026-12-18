#include <dsp_core/dsp_core.h>

// Master (task 11, spec 3.5, rows M1-M4): lookahead length, latency with the limiter on and off, the ceiling.
namespace
{
    constexpr std::array<double, 6> masterTestRates { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };
    constexpr std::array<int, 6> masterTestLookahead { 66, 72, 132, 144, 265, 288 };   // spec 1, verbatim

    struct MasterTestRig
    {
        MasterTestRig (double fs, bool limiterOn, float volumeDb = 0.0f)
        {
            refs = dspcore::addParameters (all);
            refs.master.limiter->setValueNotifyingHost (limiterOn ? 1.0f : 0.0f);

            if (! juce::exactlyEqual (volumeDb, 0.0f))   // the default is exactly 0 dB; a normalised round trip is not
                refs.master.volume->setValueNotifyingHost (refs.master.volume->convertTo0to1 (volumeDb));   // juce_RangedAudioParameter.h:123

            master = std::make_unique<dspcore::MasterDevice> (refs.master);
            master->prepare (fs, 512);
        }

        /** Runs x (both channels) through the master in 512-sample blocks; returns the left output. */
        std::vector<float> run (const std::vector<float>& x)
        {
            std::vector<float> y (x.size());

            for (size_t pos = 0; pos < x.size(); pos += 512)
            {
                const auto n = (int) std::min<size_t> (512, x.size() - pos);
                juce::AudioBuffer<float> buf (2, n);

                for (int ch = 0; ch < 2; ++ch)
                    buf.copyFrom (ch, 0, x.data() + pos, n);

                master->process (buf, {});
                std::copy (buf.getReadPointer (0), buf.getReadPointer (0) + n, y.begin() + (long) pos);
            }

            return y;
        }

        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        dspcore::ParamRefs refs;
        std::unique_ptr<dspcore::MasterDevice> master;
    };

    /** Index of the largest |y|, and the number of other non-zero samples. */
    std::pair<int, int> masterTestImpulse (const std::vector<float>& y)
    {
        const auto at = (int) std::distance (y.begin(), std::max_element (y.begin(), y.end(), [] (float a, float b) { return std::abs (a) < std::abs (b); }));
        const auto others = (int) std::count_if (y.begin(), y.end(), [] (float v) { return ! juce::exactlyEqual (v, 0.0f); }) - 1;
        return { at, others };
    }

    /** Largest |y| over [from, to), in dBFS. */
    double masterTestPeakDb (const std::vector<float>& y, size_t from, size_t to)
    {
        auto peak = 0.0f;

        for (auto n = from; n < to; ++n)
            peak = std::max (peak, std::abs (y[n]));

        return 20.0 * std::log10 ((double) peak);
    }
}

class MasterTests final : public juce::UnitTest
{
public:
    MasterTests() : juce::UnitTest ("Master", "dsp_core") {}

    void runTest() override
    {
        testLookaheadLength();
        testImpulsePosition();
        testCeiling();
        testRelease();
    }

private:
    void testLookaheadLength()
    {
        beginTest ("L_lim = round(0.0015 fs) at the six rates; the master reports it");

        for (size_t i = 0; i < masterTestRates.size(); ++i)
        {
            MasterTestRig rig (masterTestRates[i], true);
            expectEquals (dspcore::lookaheadSamples (masterTestRates[i]), masterTestLookahead[i]);
            expectEquals (rig.master->latencySamples(), masterTestLookahead[i]);
        }
    }

    void testImpulsePosition()
    {
        beginTest ("M3 logic: the impulse comes out at exactly L_lim, limiter on and off");

        for (size_t i = 0; i < masterTestRates.size(); ++i)
            for (const auto on : { true, false })
            {
                MasterTestRig rig (masterTestRates[i], on);
                std::vector<float> x ((size_t) masterTestRates[i] / 10, 0.0f);
                x[0] = 1.0f;
                const auto [at, others] = masterTestImpulse (rig.run (x));
                expectEquals (at, masterTestLookahead[i], juce::String (masterTestRates[i]) + (on ? " on" : " off"));
                expectEquals (others, 0);
            }
    }

    void testCeiling()
    {
        beginTest ("limiter on: a +12 dBFS sine never exceeds -1 dBFS; off: passes unchanged after L_lim");

        constexpr double fs = 48000.0;
        std::vector<float> x (48000);

        for (size_t n = 0; n < x.size(); ++n)
            x[n] = 3.98f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * (double) n / fs);

        MasterTestRig on (fs, true), off (fs, false);
        const auto yOn = on.run (x), yOff = off.run (x);
        const auto peak = std::abs (*std::max_element (yOn.begin(), yOn.end(), [] (float a, float b) { return std::abs (a) < std::abs (b); }));
        expectLessOrEqual (peak, juce::Decibels::decibelsToGain (-1.0f) * 1.0001f);

        for (size_t n = 72; n < x.size(); ++n)
            if (! juce::exactlyEqual (yOff[n], x[n - 72]))
                return expect (false, "limiter off changed sample " + juce::String ((int) n));
    }

    void testRelease()
    {
        beginTest ("limiter: +12 dB burst then a -12 dBFS sine: ceiling, 100 ms release, volume before the limiter");

        constexpr double fs = 48000.0;
        constexpr size_t lookahead = 72, burstEnd = 12000, total = burstEnd + 72000;   // 0.25 s burst, 1.5 s after
        constexpr auto quiet = 0.25118864f;                                            // -12 dBFS
        const auto w = 2.0 * juce::MathConstants<double>::pi * 1000.0 / fs;
        std::vector<float> x (total);

        for (size_t n = 0; n < total; ++n)   // the quiet cosine is at a peak at burstEnd + L (1.5 periods): see below
            x[n] = n < burstEnd ? 3.98107171f * (float) std::sin (w * (double) n) : quiet * (float) std::cos (w * (double) (n - burstEnd));

        MasterTestRig rig (fs, true);
        const auto y = rig.run (x);
        const auto burstPeak = masterTestPeakDb (y, 0, burstEnd + lookahead);
        expectGreaterOrEqual (burstPeak, -1.01, "burst peak");
        expectLessOrEqual (burstPeak, -1.0 + 0.01, "burst peak");

        // Output m is x[m - L] times the gain. The last loud input leaves the L + 1 window at m = burstEnd + L, and
        // the box target is back at 1 at m = burstEnd + 2L: release starts there, and 4,800 samples (100 ms) later the
        // deficit 1 - g must be e^-1 of the deficit at the start (spec 3.5, 100 ms exponential). Both samples sit on
        // a peak of the quiet cosine, so y / x is well conditioned. Tolerance 0.001 on the ratio: 4,800 float gain
        // updates can drift at most 4800 x 6e-8 = 2.9e-4 on a 0.78 x e^-1 = 0.29 deficit (0.0004 on the ratio); a
        // 10 % error in the release time moves the ratio by 0.035.
        const auto deficit = [&] (size_t m) { return 1.0 - (double) y[m] / (double) x[m - lookahead]; };
        const auto releaseStart = burstEnd + 2 * lookahead;
        expectGreaterThan (deficit (releaseStart), 0.7, "the burst gain is still held when release starts");
        expectWithinAbsoluteError (deficit (releaseStart + 4800) / deficit (releaseStart), std::exp (-1.0), 0.001);

        for (auto m = burstEnd + (size_t) fs; m < total; ++m)   // 1 s after the burst ends: back to 0 +- 0.01 dB
            if (std::abs (x[m - lookahead]) > 0.5f * quiet)
                if (std::abs (juce::Decibels::gainToDecibels (y[m] / x[m - lookahead])) > 0.01f)
                    return expect (false, "gain not back at 0 dB at sample " + juce::String ((int) m));

        MasterTestRig loud (fs, true, 6.0f);   // +6 dB volume, applied before the limiter: the ceiling still holds
        const auto yLoud = loud.run (x);
        expectLessOrEqual (masterTestPeakDb (yLoud, 0, total), 20.0 * std::log10 (juce::Decibels::decibelsToGain (-1.0) * 1.0001));
    }
};

static MasterTests masterTests;
