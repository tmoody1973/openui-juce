#include <dsp_core/dsp_core.h>

#include <cmath>

// Drive and Limiter in the effect slot (task 9). Registered under the same name as FxSlotTests.cpp ("Fx slot"), so
// `dsp_tests --test "Fx slot"` runs both files.
namespace
{
    constexpr std::array<double, 5> driveTestRates { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 };

    /** Parameters and one slot over the real table of kinds; feeds a mono signal on both channels. */
    struct DriveTestRig
    {
        DriveTestRig() { refs = dspcore::addParameters (all); }

        const dspcore::FxRefs& fx() const { return refs.fx[0]; }

        void make (double fs)
        {
            slot = std::make_unique<dspcore::FxSlot> (refs.fx[0]);
            slot->prepare (fs, 512);
        }

        /** Processes x[from, to) into y[from, to) in blocks of `block` (left channel kept). */
        void run (const std::vector<float>& x, std::vector<float>& y, int from, int to, int block)
        {
            for (int pos = from; pos < to; pos += block)
            {
                const auto n = juce::jmin (block, to - pos);
                juce::AudioBuffer<float> buf (2, n);

                for (int ch = 0; ch < 2; ++ch)
                    buf.copyFrom (ch, 0, x.data() + pos, n);

                slot->process (buf, {});
                std::copy (buf.getReadPointer (0), buf.getReadPointer (0) + n, y.begin() + pos);
            }
        }

        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        dspcore::ParamRefs refs;
        std::unique_ptr<dspcore::FxSlot> slot;
    };

    std::array<float, dspcore::numFxParams> driveTestP (float p1, float p2, float p3)
    {
        return { p1, p2, p3, 0.0f, 0.0f, 0.0f };
    }

    /** Largest |s[i] - s[i - 1]| for i in [from, to). */
    double driveTestLargestStep (const std::vector<float>& s, int from, int to)
    {
        double worst = 0.0;

        for (int i = juce::jmax (1, from); i < to; ++i)
            worst = juce::jmax (worst, (double) std::abs (s[(size_t) i] - s[(size_t) i - 1]));

        return worst;
    }

    /** The 32-sample step boundary in [from, from + 48 x 32) where the old and new dry delays differ most on x:
        max |x[s] - x[s - latency]|. A switch there shows any jump in the dry path at its largest. */
    int driveTestSwitchPoint (const std::vector<float>& x, int from, int latency, float& difference)
    {
        int best = from;
        difference = -1.0f;

        for (int s = from; s < from + 48 * 32; s += 32)
        {
            const auto d = std::abs (x[(size_t) s] - x[(size_t) (s - latency)]);

            if (d > difference)
            {
                difference = d;
                best = s;
            }
        }

        return best;
    }

    struct DriveSwitchResult
    {
        int latency = 0, s1 = 0, s2 = 0;
        float d1 = 0.0f, d2 = 0.0f;
        double worst = 0.0, sine = 0.0;
    };
}

struct DriveLimiterTests final : public juce::UnitTest
{
    DriveLimiterTests() : UnitTest ("Fx slot", "dsp_core") {}

    void runTest() override
    {
        testDriveAndLimiterBuilt();
        testDriveMappings();
        testLimiterMappings();
        testNoStepSwitchingEqAndDrive();
    }

    /** Ruling 2 (task 9): L_os at each rate, raw and as reported; the slot reports it whether bypassed or not. */
    void testDriveAndLimiterBuilt()
    {
        beginTest ("Drive reports L_os; Limiter has no latency");

        for (const auto fs : driveTestRates)
        {
            dspcore::DriveEngine drive;
            drive.reset();   // before prepare: must be safe
            drive.prepare ({ fs, 512, 2 });
            const auto raw = drive.oversamplingLatency();
            expect (drive.latencySamples() > 0, "Drive has latency");
            expect (std::abs (raw - (float) drive.latencySamples()) < 1.0e-3f, "integer latency on: " + juce::String (raw, 6));

            for (const auto bypassed : { false, true })
            {
                DriveTestRig rig;
                *rig.fx().type = 6;
                *rig.fx().bypass = bypassed;
                rig.make (fs);
                expectEquals (rig.slot->latencySamples(), drive.latencySamples());
            }

            dspcore::LimiterEngine limiter;
            limiter.prepare ({ fs, 512, 2 });
            expectEquals (limiter.latencySamples(), 0);
            logMessage ("L_os at " + juce::String (fs) + " Hz: getLatencyInSamples() = " + juce::String (raw, 9)
                        + ", reported " + juce::String (drive.latencySamples()));
        }
    }

    /** Spec 3.3.7 endpoints: drive 0 / +36 dB, tone 1 kHz / 20 kHz = off, trim -24 / +6 dB. */
    void testDriveMappings()
    {
        beginTest ("Drive p mappings at the endpoints");
        dspcore::DriveEngine drive;
        drive.prepare ({ 48000.0, 512, 2 });

        drive.setParams (driveTestP (0.0f, 0.0f, 0.0f), 120.0);
        expectWithinAbsoluteError (drive.driveGain(), 1.0f, 1.0e-6f);
        expect (drive.toneActive(), "tone on at p2 = 0");
        expectWithinAbsoluteError (drive.toneCutoffHz(), 1000.0f, 1.0e-3f);
        expectWithinAbsoluteError (juce::Decibels::gainToDecibels (drive.trimGain()), -24.0f, 1.0e-4f);

        drive.setParams (driveTestP (1.0f, 1.0f, 1.0f), 120.0);
        expectWithinAbsoluteError (juce::Decibels::gainToDecibels (drive.driveGain()), 36.0f, 1.0e-4f);
        expect (! drive.toneActive(), "tone off at p2 = 1 (20 kHz)");
        expectWithinAbsoluteError (juce::Decibels::gainToDecibels (drive.trimGain()), 6.0f, 1.0e-4f);
    }

    /** Spec 3.3.8 endpoints: threshold -24 / 0 dB, release 1 / 1000 ms. */
    void testLimiterMappings()
    {
        beginTest ("Limiter p mappings at the endpoints");
        dspcore::LimiterEngine limiter;
        limiter.prepare ({ 48000.0, 512, 2 });

        limiter.setParams (driveTestP (0.0f, 0.0f, 0.0f), 120.0);
        expectWithinAbsoluteError (limiter.thresholdDb(), -24.0f, 1.0e-5f);
        expectWithinAbsoluteError (limiter.releaseMs(), 1.0f, 1.0e-5f);

        limiter.setParams (driveTestP (1.0f, 1.0f, 0.0f), 120.0);
        expectWithinAbsoluteError (limiter.thresholdDb(), 0.0f, 1.0e-5f);
        expectWithinAbsoluteError (limiter.releaseMs(), 1000.0f, 1.0e-2f);
    }

    /** EQ (neutral p, the parameter defaults) -> Drive (near-linear: 0 dB drive, tone off, trim 0) -> EQ on a steady
        1 kHz sine at 48 kHz. The p-values change with the type, so each engine runs at its own setting: the
        outgoing one keeps the values it had, the incoming one starts at the new ones (FxSlot::switchType). */
    DriveSwitchResult runEqDriveEq (bool bypassed)
    {
        constexpr auto fs = 48000.0;
        DriveTestRig rig;
        *rig.fx().mix = bypassed ? 100.0f : 50.0f;
        *rig.fx().bypass = bypassed;
        rig.make (fs);
        const std::array<float, 3> eqNeutral { rig.fx().p[0]->get(), rig.fx().p[1]->get(), rig.fx().p[2]->get() };
        const std::array<float, 3> driveLinear { 0.0f, 1.0f, 0.8f };   // 0 dB, tone off, trim (0 + 24) / 30 = 0 dB

        const auto total = 16000;
        std::vector<float> x ((size_t) total), y (x.size());

        for (int i = 0; i < total; ++i)
            x[(size_t) i] = 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / fs);

        DriveSwitchResult r;
        dspcore::DriveEngine probe;
        probe.prepare ({ fs, 512, 2 });
        r.latency = probe.latencySamples();
        r.s1 = driveTestSwitchPoint (x, 3200, r.latency, r.d1);
        r.s2 = driveTestSwitchPoint (x, 9600, r.latency, r.d2);

        auto setType = [&] (int type, const std::array<float, 3>& p)
        {
            for (size_t i = 0; i < p.size(); ++i)
                *rig.fx().p[i] = p[i];

            *rig.fx().type = type;
        };

        rig.run (x, y, 0, r.s1, 32);
        setType (6, driveLinear);
        rig.run (x, y, r.s1, r.s2, 32);
        expectEquals (rig.slot->latencySamples(), r.latency);
        setType (0, eqNeutral);
        rig.run (x, y, r.s2, total, 32);
        expectEquals (rig.slot->latencySamples(), 0);

        r.sine = driveTestLargestStep (x, 1, total);
        r.worst = driveTestLargestStep (y, 200, total);
        return r;
    }

    /** Ruling 3 (task 9) and fix round 1: the dry path has no step, bypassed and at mix 50. Bound: the steady sine's
        own largest step x 1.01. Switch points are where the old and new delayed values differ most. */
    void testNoStepSwitchingEqAndDrive()
    {
        beginTest ("realTable: EQ <-> Drive leaves no step in the dry path");

        for (const auto bypassed : { true, false })
        {
            const auto r = runEqDriveEq (bypassed);
            const auto label = juce::String (bypassed ? "bypassed" : "mix 50");
            expect (r.latency > 0 && r.latency % 48 != 0, "L_os " + juce::String (r.latency) + " is not a whole number of 48-sample sine periods");
            expect (r.worst <= r.sine * 1.01, label + ": largest step " + juce::String (r.worst) + " vs sine " + juce::String (r.sine));
            logMessage (label + ": L_os " + juce::String (r.latency) + ", switches at " + juce::String (r.s1) + " (|x[s] - x[s - L]| "
                        + juce::String (r.d1) + ") and " + juce::String (r.s2) + " (" + juce::String (r.d2) + "); largest step "
                        + juce::String (r.worst, 7) + ", sine " + juce::String (r.sine, 7) + ", ratio " + juce::String (r.worst / r.sine, 5));
        }
    }
};

static DriveLimiterTests driveLimiterTests;
