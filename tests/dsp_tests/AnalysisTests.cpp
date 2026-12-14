#include <dsp_core/dsp_core.h>

// Analysis (task 11, spec 3.6, rows A1-A6): K-weighting table, gating, suggested gain, true peak, the scope FIFO.
namespace
{
    using dspcore::LoudnessMeter;

    /** The power whose loudness is `lufs` (inverse of BS.1770-5 eq. 2 with one channel). */
    double analysisTestPower (double lufs) { return std::pow (10.0, (lufs + 0.691) / 10.0); }

    /** One 100 ms block fed as its ten 10 ms sub-blocks (Amendment 10). */
    void analysisTestBlock (dspcore::LoudnessMeter& meter, double power, float truePeak)
    {
        for (int i = 0; i < dspcore::LoudnessMeter::subBlocksPerBlock; ++i)
            meter.addSubBlock (power, truePeak);
    }

    /** Pushes a stereo signal (same on both channels) through the tap in 512-sample blocks, reading after each. */
    dspcore::AnalysisReadout analysisTestRun (dspcore::AnalysisTap& tap, const std::vector<float>& x)
    {
        dspcore::AnalysisReadout last;

        for (size_t pos = 0; pos < x.size(); pos += 512)
        {
            const auto n = (int) std::min<size_t> (512, x.size() - pos);
            juce::AudioBuffer<float> buf (2, n);

            for (int ch = 0; ch < 2; ++ch)
                buf.copyFrom (ch, 0, x.data() + pos, n);

            tap.push (buf);
            last = tap.read();
        }

        return last;
    }

    /** A 997 Hz sine at `dbfs` peak level, continuing the phase of x. */
    void analysisTestSine (std::vector<float>& x, double dbfs, double seconds)
    {
        const auto amplitude = std::pow (10.0, dbfs / 20.0);
        const auto start = x.size();
        x.resize (start + (size_t) std::lround (seconds * 48000.0));

        for (auto n = start; n < x.size(); ++n)
            x[n] = (float) (amplitude * std::sin (2.0 * juce::MathConstants<double>::pi * 997.0 * (double) n / 48000.0));
    }
}

class AnalysisTests final : public juce::UnitTest
{
public:
    AnalysisTests() : juce::UnitTest ("Analysis", "dsp_core") {}

    void runTest() override
    {
        testKWeightingTable();
        testAbsoluteGate();
        testRelativeGate();
        testTapLoudness();
        testMomentaryTenMillisecondStep();
        testAbsoluteGateFloorsRelativeGate();
        testResetCapture();
        testResetCaptureClearsBlockTruePeak();
        testTapResetDropsQueuedBlocks();
        testSuggestedGain();
        testLoudestMoments();
        testTruePeak();
        testTruePeakReadout();
        testScope();
    }

private:
    void testKWeightingTable()
    {
        beginTest ("A3 logic: K-weighting at 48 kHz is the BS.1770 table, exactly");

        // Rec. ITU-R BS.1770-5 (11/2023), Annex 1, Table 1 (p. 4) and Table 2 (p. 5).
        const auto c = dspcore::KWeighting::coefficientsFor (48000.0);
        const auto same = [] (const dspcore::KBiquadCoefficients& k, std::array<double, 5> want)
        {
            return juce::exactlyEqual (k.b0, want[0]) && juce::exactlyEqual (k.b1, want[1]) && juce::exactlyEqual (k.b2, want[2])
                && juce::exactlyEqual (k.a1, want[3]) && juce::exactlyEqual (k.a2, want[4]);
        };
        expect (same (c.shelf, { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 }), "stage 1");
        expect (same (c.highPass, { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 }), "stage 2");

        const auto other = dspcore::KWeighting::coefficientsFor (44100.0);
        expect (! juce::exactlyEqual (other.shelf.b0, c.shelf.b0), "44.1 kHz uses the bilinear transform, not the 48 kHz table");
    }

    void testAbsoluteGate()
    {
        beginTest ("integrated: a block below -70 LUFS is ignored (absolute gate)");

        std::vector<double> blocks (20, analysisTestPower (-23.0));
        blocks.push_back (analysisTestPower (-80.0));
        expectWithinAbsoluteError (LoudnessMeter::gatedLoudness (blocks), -23.0, 1e-9);

        beginTest ("integrated: every block at -75 LUFS is silence (without the absolute gate it reads -75.0)");

        const auto quiet = LoudnessMeter::gatedLoudness (std::vector<double> (100, analysisTestPower (-75.0)));
        expect (std::isinf (quiet) && quiet < 0.0, "got " + juce::String (quiet));

        beginTest ("integrated: the absolute gate moves the relative gate");

        // 10 blocks at -23, 10 at -40, 5,000 at -90 LUFS. Powers relative to -23 LUFS: 1, 10^-1.7, 10^-6.7.
        // With the absolute gate the -90 blocks go first: mean = (10 + 10 x 0.0199526) / 20 = 0.509976,
        //   -23 + 10 log10(0.509976) = -25.9245 LUFS, so Gamma_r = -35.9245: the -40 blocks go too and I = -23.0.
        // Without it: mean = (10 + 0.199526 + 5000 x 1.99526e-7) / 5020 = 0.00203198, -49.9208 LUFS, so Gamma_r = -59.9208
        //   keeps the -23 and -40 blocks and I = -25.9245. (Checked in NumPy.)
        std::vector<double> mixed (10, analysisTestPower (-23.0));
        mixed.insert (mixed.end(), 10, analysisTestPower (-40.0));
        mixed.insert (mixed.end(), 5000, analysisTestPower (-90.0));
        expectWithinAbsoluteError (LoudnessMeter::gatedLoudness (mixed), -23.0, 1e-9);
    }

    void testRelativeGate()
    {
        beginTest ("integrated: a block 11 LU below the rest is ignored, 9 LU below is kept (relative gate)");

        std::vector<double> blocks (20, analysisTestPower (-23.0));
        blocks.push_back (analysisTestPower (-34.0));
        expectWithinAbsoluteError (LoudnessMeter::gatedLoudness (blocks), -23.0, 1e-9);

        blocks.back() = analysisTestPower (-32.0);
        const auto kept = LoudnessMeter::lufs ((20.0 * analysisTestPower (-23.0) + analysisTestPower (-32.0)) / 21.0);
        expectWithinAbsoluteError (LoudnessMeter::gatedLoudness (blocks), kept, 1e-9);

        beginTest ("integrated: Gamma_r comes from the mean power, not the mean of the LUFS values");

        // 10 blocks at -20, 10 at -45 and one at -35 LUFS. Mean power: -23.1948 LUFS, Gamma_r = -33.1948, so only the
        // -20 blocks stay: I = -20.0. The mean of the LUFS values is -32.6190, which would put Gamma_r at -42.6190
        // and keep the -35 block: I = -20.4002. (Checked in NumPy.)
        std::vector<double> spread (10, analysisTestPower (-20.0));
        spread.insert (spread.end(), 10, analysisTestPower (-45.0));
        spread.push_back (analysisTestPower (-35.0));
        expectWithinAbsoluteError (LoudnessMeter::gatedLoudness (spread), -20.0, 1e-9);
    }

    void testTapLoudness()
    {
        beginTest ("tap: momentary, short-term and integrated of a 997 Hz stereo sine, -30 then -20 dBFS");

        // Expected values from BS.1770-5 alone (worked in NumPy): |H(997 Hz)| of the 48 kHz table is
        // +0.691014 dB, so a stereo sine at A dBFS peak has channel-sum power (10^(A/20) |H|)^2 and reads
        // A + 0.000014 LUFS per 100 ms block. 4 s at -30 then 1 s at -20 = 40 + 10 blocks (powers 0.1 and 1 x p(-20)):
        //   M = last 4 blocks          = -19.999986
        //   S = last 30 (20 low, 10 high) = -20 + 10 log10(0.4)                       = -23.979386
        //   I = 47 gating blocks: 37 low, 3 mixed (0.325, 0.55, 0.775), 7 high, none gated:
        //       -20 + 10 log10(12.35 / 47)                                            = -25.804295
        // Tolerance 0.01 LU: 997 Hz is 99.7 cycles per block, so a block's mean square is off A^2/2 by under 0.002 dB;
        // a direct simulation of the table filter on this signal lands within 0.0004 LU of all three.
        dspcore::AnalysisTap tap;
        tap.prepare (48000.0, 512);
        std::vector<float> x;
        analysisTestSine (x, -30.0, 4.0);
        analysisTestSine (x, -20.0, 1.0);

        const auto r = analysisTestRun (tap, x);
        expectWithinAbsoluteError (r.momentary, -19.999986, 0.01);
        expectWithinAbsoluteError (r.shortTerm, -23.979386, 0.01);
        expectWithinAbsoluteError (r.integrated, -25.804295, 0.01);
    }

    void testMomentaryTenMillisecondStep()
    {
        beginTest ("momentary on a 10 ms step (Amendment 10): a 400 ms tone 40 ms off the 100 ms grid reads its full level");

        // 1.04 s of silence, 400 ms of 997 Hz at -20 dBFS, 1 s of silence. The tone fills one 400 ms window that
        // starts on a 10 ms step, so max momentary = -20 LUFS (+0.000014, testTapLoudness). On the 100 ms grid no
        // window holds it whole: best 360 of 400 ms = -20 + 10 log10(0.9) = -20.46. Tolerance 0.1 LU, as row A5.
        dspcore::AnalysisTap tap;
        tap.prepare (48000.0, 512);
        std::vector<float> x ((size_t) 49920, 0.0f);
        analysisTestSine (x, -20.0, 0.4);
        x.resize (x.size() + 48000, 0.0f);

        analysisTestRun (tap, x);
        expectWithinAbsoluteError (tap.capture (dspcore::Standard::ebuR128).maxMomentary, -20.0, 0.1);
    }

    void testAbsoluteGateFloorsRelativeGate()
    {
        beginTest ("integrated: when Gamma_r < -70 the second stage still gates at -70 (jmax of the two gates)");

        // 10 blocks at -65 and 10 at -72 LUFS. Stage 1 keeps the -65 blocks: Gamma_r = -75. Gating at -75 alone
        // would let the -72 blocks back in: mean power (1 + 10^-0.7) / 2 relative to -65 LUFS = -67.2202 LUFS.
        // Gating at max(-70, -75) = -70 keeps only the -65 blocks: I = -65.0.
        std::vector<double> blocks (10, analysisTestPower (-65.0));
        blocks.insert (blocks.end(), 10, analysisTestPower (-72.0));
        expectWithinAbsoluteError (LoudnessMeter::gatedLoudness (blocks), -65.0, 1e-9);
    }

    void testResetCapture()
    {
        beginTest ("resetCapture: loud audio, reset, quiet audio -> the capture shows only the quiet level");

        LoudnessMeter meter;
        meter.prepare();

        for (int i = 0; i < 30; ++i)
            analysisTestBlock (meter, analysisTestPower (-10.0), 1.0f);

        meter.resetCapture();

        for (int i = 0; i < 35; ++i)
            analysisTestBlock (meter, analysisTestPower (-40.0), 0.01f);

        const auto r = meter.capture (dspcore::Standard::ebuR128);
        expectWithinAbsoluteError (r.integrated, -40.0, 1e-9);
        expectWithinAbsoluteError (r.maxMomentary, -40.0, 1e-9);
        expectWithinAbsoluteError (r.maxShortTerm, -40.0, 1e-9);
        expectWithinAbsoluteError (r.maxTruePeakDb, -40.0, 1e-6);
        expect (! r.loudest.empty());

        for (const auto& peak : r.loudest)
            expectLessOrEqual (peak.lufs, -40.0 + 1e-9);
    }

    void testResetCaptureClearsBlockTruePeak()
    {
        beginTest ("resetCapture also clears the latest block's true peak (parked item 2f)");

        LoudnessMeter meter;
        meter.prepare();
        analysisTestBlock (meter, analysisTestPower (-10.0), 0.9f);
        expectWithinAbsoluteError (meter.blockTruePeakDb(), 20.0 * std::log10 (0.9), 1e-6);

        meter.resetCapture();
        expect (std::isinf (meter.blockTruePeakDb()) && meter.blockTruePeakDb() < 0.0, "-inf after reset");
    }

    void testTapResetDropsQueuedBlocks()
    {
        beginTest ("resetCapture through the tap: queued sub-blocks and the half-built one before the reset are dropped");

        dspcore::AnalysisTap tap;
        tap.prepare (48000.0, 512);
        std::vector<float> loud;
        // 2.055 s = 205 whole 10 ms sub-blocks, queued (no read() in between), plus half a sub-block (240 samples)
        // still being built when the reset comes: the partial-block path of followReset().
        analysisTestSine (loud, -6.0, 2.055);

        for (size_t pos = 0; pos < loud.size(); pos += 512)
        {
            const auto n = (int) std::min<size_t> (512, loud.size() - pos);
            juce::AudioBuffer<float> buf (2, n);

            for (int ch = 0; ch < 2; ++ch)
                buf.copyFrom (ch, 0, loud.data() + pos, n);

            tap.push (buf);
        }

        tap.resetCapture();
        std::vector<float> quiet;
        analysisTestSine (quiet, -36.0, 3.0);
        const auto r = analysisTestRun (tap, quiet);
        const auto c = tap.capture (dspcore::Standard::ebuR128);

        // The quiet sine runs 3 s, so S covers only it; I agrees with S unless a loud queued block leaked in.
        expectWithinAbsoluteError (r.integrated, r.shortTerm, 0.05);
        expectLessThan (c.maxMomentary, -30.0);
        expectLessThan (c.maxTruePeakDb, -30.0);
    }

    void testSuggestedGain()
    {
        beginTest ("suggested gain is lowered so true peak + gain <= the limit");

        using dspcore::Standard;
        auto r = LoudnessMeter::makeReport (Standard::ebuR128, -30.0, -2.0, -28.0, -29.0, {});
        expectWithinAbsoluteError (r.suggestedGainDb, 1.0, 1e-12);   // -23 - -30 = 7, but -2 + 7 > -1
        expect (! r.pass);

        r = LoudnessMeter::makeReport (Standard::ebuR128, -30.0, -20.0, -28.0, -29.0, {});
        expectWithinAbsoluteError (r.suggestedGainDb, 7.0, 1e-12);

        r = LoudnessMeter::makeReport (Standard::atscA85, -23.0, -3.0, -20.0, -21.0, {});
        expectWithinAbsoluteError (r.suggestedGainDb, -1.0, 1e-12);
        expect (r.pass, "ATSC A/85: -23 is within -24 +- 2 and -3 dBTP <= -2");
    }

    void testLoudestMoments()
    {
        beginTest ("capture: five short-term peaks at least 3 s apart, loudest first");

        std::vector<double> v (200, -40.0);
        v[10] = -10.0;
        v[25] = -11.0;   // 1.5 s after the loudest: skipped
        v[50] = -15.0;
        const auto peaks = LoudnessMeter::loudestMoments (v, 0);
        expectEquals ((int) peaks.size(), 5);
        expectWithinAbsoluteError (peaks[0].seconds, 1.1, 1e-12);
        expectWithinAbsoluteError (peaks[1].lufs, -15.0, 1e-12);

        for (size_t i = 0; i < peaks.size(); ++i)
            for (size_t j = i + 1; j < peaks.size(); ++j)
                expectGreaterOrEqual (std::abs (peaks[i].seconds - peaks[j].seconds), 3.0 - 1e-9);
    }

    void testTruePeak()
    {
        beginTest ("true peak: an fs/4 sine sampled at +-45 degrees reads 0 dBTP; its sample peak reads -3.01");

        dspcore::AnalysisTap tap;
        tap.prepare (48000.0, 512);
        std::vector<float> x (48000);

        for (size_t n = 0; n < x.size(); ++n)
            x[n] = (float) std::sin (juce::MathConstants<double>::halfPi * (double) n + juce::MathConstants<double>::pi / 4.0);

        const auto r = analysisTestRun (tap, x);
        expectWithinAbsoluteError (r.truePeakDb, 0.0, 0.2);
        expectWithinAbsoluteError (r.peakDb[0], -3.0103, 0.01);
    }

    void testTruePeakReadout()
    {
        beginTest ("$true_peak is the latest 100 ms block's true peak; the capture keeps the max since reset");

        dspcore::AnalysisTap tap;
        tap.prepare (48000.0, 512);
        std::vector<float> x (24000);

        for (size_t n = 0; n < x.size(); ++n)   // 0 dBTP, as in testTruePeak
            x[n] = (float) std::sin (juce::MathConstants<double>::halfPi * (double) n + juce::MathConstants<double>::pi / 4.0);

        analysisTestSine (x, -20.0, 0.5);
        const auto r = analysisTestRun (tap, x);
        expectWithinAbsoluteError (r.truePeakDb, -20.0, 0.1);
        expectWithinAbsoluteError (tap.capture (dspcore::Standard::ebuR128).maxTruePeakDb, 0.0, 0.2);
    }

    void testScope()
    {
        beginTest ("scope FIFO (design 6.6): read() delivers the latest mono samples in order");

        dspcore::AnalysisTap tap;
        tap.prepare (48000.0, 512);
        std::vector<float> x (3000);

        for (size_t n = 0; n < x.size(); ++n)
            x[n] = (float) n / 4096.0f;

        analysisTestRun (tap, x);
        std::array<float, 100> scope {};
        tap.copyScope (scope.data(), (int) scope.size());

        for (size_t i = 0; i < scope.size(); ++i)
            expectEquals (scope[i], x[x.size() - scope.size() + i]);
    }
};

static AnalysisTests analysisTests;
