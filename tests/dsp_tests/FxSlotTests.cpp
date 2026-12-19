#include <dsp_core/dsp_core.h>

#include <cmath>

namespace
{
    using dspcore::FxEngine;
    using dspcore::FxKindRow;
    using dspcore::FxSlot;
    using dspcore::numFxParams;

    constexpr std::array<double, 4> fxTestRates { 44100.0, 48000.0, 96000.0, 192000.0 };

    /** Test engine: out = gain x in delayed by `delay` samples (0 to 7), reporting that latency. */
    class FxTestStub final : public FxEngine
    {
    public:
        FxTestStub (float g, int d) : gain (g), delay (d) {}

        void prepare (const juce::dsp::ProcessSpec&) override {}
        void reset() noexcept override { history = {}; position = {}; }
        void setParams (const std::array<float, numFxParams>&, double) noexcept DSPCORE_NONBLOCKING override {}
        int latencySamples() const noexcept override { return delay; }

        void process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING override
        {
            for (size_t ch = 0; ch < block.getNumChannels() && ch < 2; ++ch)
                for (size_t i = 0; i < block.getNumSamples(); ++i)
                {
                    const auto in = block.getSample ((int) ch, (int) i);

                    if (delay == 0)
                    {
                        block.setSample ((int) ch, (int) i, in * gain);
                        continue;
                    }

                    auto& pos = position[ch];
                    block.setSample ((int) ch, (int) i, history[ch][(size_t) pos] * gain);
                    history[ch][(size_t) pos] = in;
                    pos = (pos + 1) % delay;
                }
        }

    private:
        float gain;
        int delay;
        std::array<std::array<float, 8>, 2> history {};
        std::array<int, 2> position {};
    };

    /** Test engine: remembers the first and latest p-values and tempo it was given since reset(). */
    struct FxTestProbeLog
    {
        std::array<float, numFxParams> first {}, last {};
        double bpm = 0.0;
        int calls = 0;   // setParams calls, never reset: tests count differences
        bool gotFirst = false;
    };

    FxTestProbeLog fxTestProbeLog;

    class FxTestProbe final : public FxEngine
    {
    public:
        void prepare (const juce::dsp::ProcessSpec&) override {}
        void reset() noexcept override { fxTestProbeLog.gotFirst = false; }
        void process (juce::dsp::AudioBlock<float>) noexcept DSPCORE_NONBLOCKING override {}

        void setParams (const std::array<float, numFxParams>& p, double bpm) noexcept DSPCORE_NONBLOCKING override
        {
            if (! fxTestProbeLog.gotFirst)
            {
                fxTestProbeLog.first = p;
                fxTestProbeLog.gotFirst = true;
            }

            fxTestProbeLog.last = p;
            fxTestProbeLog.bpm = bpm;
            ++fxTestProbeLog.calls;
        }
    };

    /** Test engine: passes audio through and, the first time it is processed after being armed, writes the type
        parameter (so the type changes inside one host block). */
    juce::AudioParameterInt* fxTestSwitchParam = nullptr;
    int fxTestSwitchTo = 0;
    bool fxTestSwitchArmed = false;

    class FxTestSwitcher final : public FxEngine
    {
    public:
        void prepare (const juce::dsp::ProcessSpec&) override {}
        void reset() noexcept override {}
        void setParams (const std::array<float, numFxParams>&, double) noexcept DSPCORE_NONBLOCKING override {}

        void process (juce::dsp::AudioBlock<float>) noexcept DSPCORE_NONBLOCKING override
        {
            if (fxTestSwitchArmed && fxTestSwitchParam != nullptr)
            {
                // setValue, not operator= (which notifies listeners under a lock, juce_AudioProcessorParameter.cpp:59-62):
                // the slot reads only the parameter's atomic, and a lock here is an RTSan report.
                static_cast<juce::AudioProcessorParameter*> (fxTestSwitchParam)->setValue (fxTestSwitchParam->convertTo0to1 ((float) fxTestSwitchTo));
                fxTestSwitchArmed = false;
            }
        }
    };

    /** Test engine: passes audio through and records the first 4096 left-channel input samples since reset(). */
    std::array<float, 4096> fxTestRecorded {};
    int fxTestRecordedCount = 0;

    class FxTestRecorder final : public FxEngine
    {
    public:
        void prepare (const juce::dsp::ProcessSpec&) override {}
        void reset() noexcept override { fxTestRecordedCount = 0; }
        void setParams (const std::array<float, numFxParams>&, double) noexcept DSPCORE_NONBLOCKING override {}

        void process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING override
        {
            for (size_t i = 0; i < block.getNumSamples() && fxTestRecordedCount < (int) fxTestRecorded.size(); ++i)
                fxTestRecorded[(size_t) fxTestRecordedCount++] = block.getSample (0, (int) i);
        }
    };

    /** The fade shape (amendment 10 C(iii)): 0.5 - 0.5 cos (pi x), x = (k + 1) / N. */
    double fxTestShape (int k, int n) { return k + 1 >= n ? 1.0 : 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * (k + 1) / n); }

    std::unique_ptr<FxEngine> fxTestMakeUnity() { return std::make_unique<FxTestStub> (1.0f, 0); }
    std::unique_ptr<FxEngine> fxTestMakeZero() { return std::make_unique<FxTestStub> (0.0f, 0); }
    std::unique_ptr<FxEngine> fxTestMakeHalfDelay7() { return std::make_unique<FxTestStub> (0.5f, 7); }
    std::unique_ptr<FxEngine> fxTestMakeProbe() { return std::make_unique<FxTestProbe>(); }
    std::unique_ptr<FxEngine> fxTestMakeSwitcher() { return std::make_unique<FxTestSwitcher>(); }
    std::unique_ptr<FxEngine> fxTestMakeRecorder() { return std::make_unique<FxTestRecorder>(); }

    /** Test engine for a level-dependent kind: out = 0.5 whatever the input (a compressor's make-up on an empty
        detector), so fading its input cannot fade its output. */
    class FxTestConstant final : public FxEngine
    {
    public:
        void prepare (const juce::dsp::ProcessSpec&) override {}
        void reset() noexcept override {}
        void setParams (const std::array<float, numFxParams>&, double) noexcept DSPCORE_NONBLOCKING override {}
        int latencySamples() const noexcept override { return 0; }
        void process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING override { block.fill (0.5f); }
    };

    std::unique_ptr<FxEngine> fxTestMakeConstant() { return std::make_unique<FxTestConstant>(); }

    const std::array<FxKindRow, 8> fxTestTable {{
        { 0, "Unity",     fxTestMakeUnity,       100.0f },
        { 1, "Zero",      fxTestMakeZero,        100.0f },
        { 2, "HalfDelay", fxTestMakeHalfDelay7,  100.0f },
        { 3, "NoEngine",  nullptr,               100.0f },
        { 4, "Probe",     fxTestMakeProbe,       100.0f },
        { 5, "Switcher",  fxTestMakeSwitcher,    100.0f },
        { 6, "Constant",  fxTestMakeConstant,    100.0f, true },
        { 7, "Recorder",  fxTestMakeRecorder,    100.0f }
    }};

    /** Parameters, a slot over the stub table, and a way to feed it a mono signal on both channels. */
    struct FxRig
    {
        FxRig() { refs = dspcore::addParameters (all); }

        const dspcore::FxRefs& fx() const { return refs.fx[0]; }

        void make (double fs, int maxBlock, bool stubTable = true)
        {
            slot = stubTable ? std::make_unique<FxSlot> (refs.fx[0], std::span<const FxKindRow> (fxTestTable))
                             : std::make_unique<FxSlot> (refs.fx[0]);
            slot->prepare (fs, maxBlock);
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
        std::unique_ptr<FxSlot> slot;
    };

    std::vector<float> fxTestNoise (int n, int seed = 7)
    {
        juce::Random r (seed);
        std::vector<float> x ((size_t) n);

        for (auto& v : x)
            v = r.nextFloat() * 1.6f - 0.8f;

        return x;
    }

    float fxTestDelayed (const std::vector<float>& x, int n, int delay) { return n >= delay ? x[(size_t) (n - delay)] : 0.0f; }
    int fxTestSamples (double seconds, double fs) { return (int) std::lround (seconds * fs); }
}

struct FxSlotTests final : public juce::UnitTest
{
    FxSlotTests() : UnitTest ("Fx slot", "dsp_core") {}

    void runTest() override
    {
        testKindTable();
        testLinearKindsBuilt();
        testNoEngineIsBitExact();
        testTypeCrossfade();
        testChangeDuringCrossfadeWaits();
        testBypass();
        testFadeComesFromTheOutgoingEngine();
        testSwitchInsideOneHostBlock();
        testNoStepInTheDryPathOnATypeChange();
        testMixZeroIsTheDryPath();
        testMixRamp();
        testLatencyFollowsKind();
        testBlockSizeInvariance();
        testSmoothedParams();
        testNewEngineInputFadesIn();
        testLevelDependentKindFadesItsOutput();
        testParamsEverySampleWhileMoving();
    }

    void testKindTable()
    {
        beginTest ("kindTable");
        const auto* reverb = dspcore::findKind (3);
        expect (reverb != nullptr && juce::String (reverb->name) == "Reverb", "findKind(3) is Reverb");
        expect (dspcore::findKind (9) == nullptr, "no row for 9");
        expect (dspcore::findKind (-1) == nullptr && dspcore::findKind (64) == nullptr, "no row outside 0..63");

        const char* names[] = { "EQ", "Compressor", "Delay", "Reverb", "Chorus", "Phaser", "Drive", "Limiter" };
        const float mixes[] = { 100.0f, 100.0f, 30.0f, 25.0f, 50.0f, 50.0f, 100.0f, 100.0f };   // spec 3.3.1-3.3.8

        for (int v = 0; v < 8; ++v)
        {
            const auto* row = dspcore::findKind (v);
            expect (row != nullptr, "row " + juce::String (v));

            if (row != nullptr)
            {
                expectEquals (juce::String (row->name), juce::String (names[v]));
                expectEquals (row->defaultMix, mixes[v]);
                expectEquals (row->value, v);
            }
        }

        for (int v = 8; v < dspcore::numFxTypes; ++v)
            expect (dspcore::findKind (v) == nullptr, "no row for " + juce::String (v));

        expect (dspcore::findKindIn (fxTestTable, 4) != nullptr && dspcore::findKindIn (fxTestTable, 8) == nullptr, "findKindIn uses the given table");
    }

    void testLinearKindsBuilt()
    {
        beginTest ("kinds 0-5 have engines with no latency");
        const juce::dsp::ProcessSpec spec { 48000.0, 512, 2 };

        for (int v = 0; v < 6; ++v)
        {
            const auto* row = dspcore::findKind (v);
            expect (row != nullptr && row->make != nullptr, "row " + juce::String (v) + " has an engine");

            if (row != nullptr && row->make != nullptr)
            {
                auto engine = row->make();
                engine->prepare (spec);
                expectEquals (engine->latencySamples(), 0);
            }
        }
    }

    void testNoEngineIsBitExact()
    {
        beginTest ("typeWithNoEngineIsBitExactAndZeroLatency");
        const auto x = fxTestNoise (6000);

        for (const auto type : { 9, 13, 63 })   // values with no row
            for (const auto block : { 512, 1, 100, 33 })
            {
                FxRig rig;
                *rig.fx().type = type;
                rig.make (48000.0, 512, false);
                std::vector<float> y (x.size());
                rig.run (x, y, 0, (int) x.size(), block);
                expect (std::memcmp (x.data(), y.data(), x.size() * sizeof (float)) == 0,
                        "type " + juce::String (type) + " block " + juce::String (block) + " is bit-exact");
                expectEquals (rig.slot->latencySamples(), 0);
            }

        FxRig rig;   // a stub-table row whose make is null behaves the same
        *rig.fx().type = 3;
        rig.make (48000.0, 512);
        std::vector<float> y (x.size());
        rig.run (x, y, 0, (int) x.size(), 100);
        expect (std::memcmp (x.data(), y.data(), x.size() * sizeof (float)) == 0, "null make is bit-exact");
    }

    void testTypeCrossfade()
    {
        beginTest ("typeChangeIsARaisedCosine20msCrossfade");

        for (const auto fs : fxTestRates)
        {
            FxRig rig;
            rig.make (fs, 512);
            const auto n = fxTestSamples (0.020, fs);
            const auto settle = 2000;
            std::vector<float> x ((size_t) (settle + 3 * n), 1.0f), y (x.size());
            rig.run (x, y, 0, settle, 100);
            expect (std::all_of (y.begin(), y.begin() + settle, [] (float v) { return juce::exactlyEqual (v, 1.0f); }), "unity before the change");

            *rig.fx().type = 1;
            rig.run (x, y, settle, (int) x.size(), 100);

            double worst = 0.0;
            int firstZero = -1;

            for (int i = 0; i < 3 * n; ++i)
            {
                const auto v = y[(size_t) (settle + i)];
                const auto ideal = 1.0 - fxTestShape (i, n);
                worst = juce::jmax (worst, std::abs ((double) v - ideal));

                if (firstZero < 0 && juce::exactlyEqual (v, 0.0f))
                    firstZero = i;
            }

            expect (worst < 1e-5, "raised-cosine fade at " + juce::String (fs) + ": worst deviation " + juce::String (worst));
            expect (std::abs ((firstZero + 1) - n) <= 1, "length " + juce::String (firstZero + 1) + " vs " + juce::String (n) + " at " + juce::String (fs));
            logMessage ("crossfade " + juce::String (fs) + " Hz: " + juce::String (firstZero + 1) + " samples, round(0.020 fs) = " + juce::String (n)
                        + ", worst deviation " + juce::String (worst));
        }
    }

    void testChangeDuringCrossfadeWaits()
    {
        beginTest ("aChangeDuringACrossfadeWaitsForIt");
        const auto fs = 48000.0;
        FxRig rig;
        rig.make (fs, 512);
        const auto n = fxTestSamples (0.020, fs);
        std::vector<float> x ((size_t) (4 * n + 1000), 1.0f), y (x.size());
        rig.run (x, y, 0, 500, 100);
        *rig.fx().type = 1;
        rig.run (x, y, 500, 510, 10);
        *rig.fx().type = 0;   // back, while the first fade is still running
        rig.run (x, y, 510, (int) x.size(), 100);

        const auto [lo, hi] = std::minmax_element (y.begin() + 500, y.end());
        expect (*lo >= 0.0f && *hi <= 1.0f, "stays within 0..1");
        expectEquals (*lo, 0.0f);   // the first fade finished at silence before the second began
        expectEquals (y.back(), 1.0f);

        const auto firstEnd = 500 + n;   // first sample after the first fade
        int second = -1;

        for (int i = firstEnd - 1; i < (int) x.size() && second < 0; ++i)
            if (y[(size_t) i] > 0.0f)
                second = i;

        expect (second >= firstEnd && second <= firstEnd + 32, "second fade starts at the first step after the first ends: " + juce::String (second) + " vs " + juce::String (firstEnd));
        double worst = 0.0;

        for (int k = 0; k < n + 5 && second >= 0; ++k)
            worst = juce::jmax (worst, std::abs ((double) y[(size_t) (second + k)] - fxTestShape (k, n)));

        expect (worst < 1e-5, "second fade is the raised cosine over round(0.020 fs): " + juce::String (worst));
        logMessage ("second fade starts " + juce::String (second - firstEnd) + " samples after the first ended, length " + juce::String (n));
    }

    void testFadeComesFromTheOutgoingEngine()
    {
        beginTest ("typeFadeStartsFromTheOutgoingEnginesOutput");
        const auto fs = 48000.0;
        const auto n = fxTestSamples (0.020, fs);

        for (const auto from : { 1, 2 })   // zero stub (silence); half-gain delay stub (0.5 on DC)
        {
            FxRig rig;
            *rig.fx().type = from;
            rig.make (fs, 512);
            std::vector<float> x ((size_t) (4000 + 3 * n), 1.0f), y (x.size());
            rig.run (x, y, 0, 4000, 100);
            const auto start = from == 1 ? 0.0 : 0.5;
            *rig.fx().type = 0;   // unity
            rig.run (x, y, 4000, (int) x.size(), 100);
            double worst = 0.0;

            for (int k = 0; k < 2 * n; ++k)
            {
                const auto g = fxTestShape (k, n);
                worst = juce::jmax (worst, std::abs ((double) y[(size_t) (4000 + k)] - (start * (1.0 - g) + g)));
            }

            expect (worst < 1e-5, "fade from type " + juce::String (from) + ": " + juce::String (worst));
        }
    }

    void testSwitchInsideOneHostBlock()
    {
        beginTest ("aTypeChangeInsideOneHostBlockStartsAtTheNext32SampleStep");
        const auto fs = 48000.0;
        FxRig rig;
        *rig.fx().type = 5;
        rig.make (fs, 512);
        fxTestSwitchParam = rig.fx().type;
        fxTestSwitchTo = 1;   // the zero stub
        const auto n = fxTestSamples (0.020, fs);
        std::vector<float> x ((size_t) (512 + 2 * n), 1.0f), y (x.size());
        rig.run (x, y, 0, 512, 512);   // settle: one host block
        expectEquals (y[511], 1.0f);
        fxTestSwitchArmed = true;      // the engine writes the type while this block's first step runs
        rig.run (x, y, 512, 1024, 512);
        const auto fadeStart = 512 + 32;
        double worst = 0.0;

        for (int i = 0; i < 32; ++i)
            worst = juce::jmax (worst, std::abs ((double) y[(size_t) (512 + i)] - 1.0));

        for (int k = 0; k < n && fadeStart + k < 1024; ++k)
            worst = juce::jmax (worst, std::abs ((double) y[(size_t) (fadeStart + k)] - (1.0 - fxTestShape (k, n))));

        expect (worst < 1e-5, "unity for 32 samples, then the ramp: " + juce::String (worst));
        expect (y[fadeStart] < 1.0f, "fade has started at the step boundary");
        fxTestSwitchParam = nullptr;
    }

    void testNoStepInTheDryPathOnATypeChange()
    {
        beginTest ("typeChangeBetweenDifferentLatenciesLeavesNoStepInTheDry");
        constexpr auto fs = 48000.0;

        for (const auto bypassed : { false, true })
        {
            FxRig rig;
            *rig.fx().type = 2;   // 0.5 gain, latency 7
            *rig.fx().mix = 50.0f;
            *rig.fx().bypass = bypassed;
            rig.make (fs, 512);
            const auto total = 12000;
            std::vector<float> x ((size_t) total), y (x.size());

            for (int i = 0; i < total; ++i)
                x[(size_t) i] = 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / fs);

            double ref = 0.0, worst = 0.0;

            for (int i = 1; i < total; ++i)
                ref = juce::jmax (ref, (double) std::abs (x[(size_t) i] - x[(size_t) i - 1]));

            rig.run (x, y, 0, 4000, 100);
            *rig.fx().type = 0;   // latency 0
            rig.run (x, y, 4000, 8000, 100);
            *rig.fx().type = 2;
            rig.run (x, y, 8000, total, 100);

            for (int i = 200; i < total; ++i)
                worst = juce::jmax (worst, (double) std::abs (y[(size_t) i] - y[(size_t) i - 1]));

            expect (worst <= ref * 1.01, juce::String (bypassed ? "bypassed" : "mix 50") + ": largest step " + juce::String (worst) + " vs sine " + juce::String (ref));
            logMessage (juce::String (bypassed ? "bypassed" : "mix 50") + ": largest step " + juce::String (worst) + ", steady sine " + juce::String (ref));
        }
    }

    void testBypass()
    {
        beginTest ("bypassIsA10msRaisedCosineCrossfadeToTheDelayedDry");

        for (const auto fs : fxTestRates)
        {
            FxRig rig;
            *rig.fx().type = 2;   // half gain, 7 samples
            rig.make (fs, 512);
            const auto m = fxTestSamples (0.010, fs);
            const auto a = 3000, b = a + 4 * m;
            const auto x = fxTestNoise (b + 4000);
            std::vector<float> y (x.size());
            rig.run (x, y, 0, a, 100);

            double worstBefore = 0.0, worstFade = 0.0, worstAfter = 0.0, worstBack = 0.0;

            for (int i = 20; i < a; ++i)
                worstBefore = juce::jmax (worstBefore, (double) std::abs (y[(size_t) i] - 0.5f * fxTestDelayed (x, i, 7)));

            *rig.fx().bypass = true;
            rig.run (x, y, a, b, 100);

            for (int k = 0; k < 4 * m; ++k)
            {
                const auto xd = (double) fxTestDelayed (x, a + k, 7);
                const auto g = fxTestShape (k, m);
                const auto ideal = 0.5 * xd * (1.0 - g) + xd * g;
                (k < m ? worstFade : worstAfter) = juce::jmax (k < m ? worstFade : worstAfter, std::abs ((double) y[(size_t) (a + k)] - ideal));
            }

            expectEquals (rig.slot->latencySamples(), 7);   // bypass does not change latency
            *rig.fx().bypass = false;
            rig.run (x, y, b, (int) x.size(), 100);

            double worstUnfade = 0.0;   // the engine ran all along, so there is no stale history at the un-bypass point

            for (int k = 0; k < m; ++k)
            {
                const auto xd = (double) fxTestDelayed (x, b + k, 7);
                const auto g = fxTestShape (k, m);   // wet share
                worstUnfade = juce::jmax (worstUnfade, std::abs ((double) y[(size_t) (b + k)] - (0.5 * xd * g + xd * (1.0 - g))));
            }

            for (int i = b + m; i < (int) x.size(); ++i)
                worstBack = juce::jmax (worstBack, (double) std::abs (y[(size_t) i] - 0.5f * fxTestDelayed (x, i, 7)));

            expect (worstUnfade < 1e-5, "un-bypass fade at " + juce::String (fs) + " is the raised cosine over round(0.010 fs): " + juce::String (worstUnfade));

            expect (juce::exactlyEqual (worstBefore, 0.0), "wet before: " + juce::String (worstBefore));
            expect (worstFade < 1e-5, "fade shape at " + juce::String (fs) + ": " + juce::String (worstFade));
            expect (worstAfter < 1e-6, "delayed dry once bypassed: " + juce::String (worstAfter));
            expect (juce::exactlyEqual (worstBack, 0.0), "wet again after un-bypass: " + juce::String (worstBack));
            expectEquals (rig.slot->latencySamples(), 7);
        }
    }

    void testMixZeroIsTheDryPath()
    {
        beginTest ("mixZeroGivesTheDelayedDryExactly");
        const auto x = fxTestNoise (5000);

        for (const auto type : { 0, 2 })
        {
            FxRig rig;
            *rig.fx().type = type;
            *rig.fx().mix = 0.0f;
            rig.make (48000.0, 512);
            std::vector<float> y (x.size());
            rig.run (x, y, 0, (int) x.size(), 77);
            const auto delay = type == 2 ? 7 : 0;
            int differing = 0;

            for (int i = 0; i < (int) x.size(); ++i)
                differing += juce::exactlyEqual (y[(size_t) i], fxTestDelayed (x, i, delay)) ? 0 : 1;

            expectEquals (differing, 0);
        }

        FxRig half;   // mix 50 on the unity stub gives the input back
        *half.fx().mix = 50.0f;
        half.make (48000.0, 512);
        std::vector<float> y (x.size());
        half.run (x, y, 0, (int) x.size(), 128);
        double worst = 0.0;

        for (size_t i = 0; i < x.size(); ++i)
            worst = juce::jmax (worst, (double) std::abs (y[i] - x[i]));

        expect (worst < 1e-6, "mix 50 on unity: " + juce::String (worst));
    }

    void testMixRamp()
    {
        beginTest ("mixChangeRampsOver20ms");
        const auto fs = 48000.0;
        FxRig rig;
        *rig.fx().type = 1;   // wet is silence, so the output is the dry share: 1 - mix
        rig.make (fs, 512);
        const auto n = fxTestSamples (0.020, fs);
        std::vector<float> x ((size_t) (4 * n), 1.0f), y (x.size());
        rig.run (x, y, 0, 1000, 100);
        expectEquals (y[999], 0.0f);

        *rig.fx().mix = 0.0f;
        rig.run (x, y, 1000, (int) x.size(), 100);
        bool monotone = true;

        for (int i = 1001; i < (int) x.size(); ++i)
            monotone = monotone && y[(size_t) i] >= y[(size_t) i - 1];

        expect (monotone, "rises monotonically");
        expectWithinAbsoluteError (y[(size_t) (1000 + n / 2 - 1)], 0.5f, 0.01f);
        expectEquals (y[(size_t) (1000 + n + 2)], 1.0f);
        expect (y[1000] < 0.01f, "starts at the old mix");
    }

    void testLatencyFollowsKind()
    {
        beginTest ("latencyIsTheCurrentKinds");
        FxRig rig;
        *rig.fx().type = 2;
        rig.make (48000.0, 512);
        expectEquals (rig.slot->latencySamples(), 7);
        const auto x = fxTestNoise (4000);
        std::vector<float> y (x.size());
        rig.run (x, y, 0, 1000, 100);
        *rig.fx().type = 0;
        rig.run (x, y, 1000, 2000, 100);
        expectEquals (rig.slot->latencySamples(), 0);
        *rig.fx().type = 2;
        rig.run (x, y, 2000, 4000, 100);
        expectEquals (rig.slot->latencySamples(), 7);
    }

    void testBlockSizeInvariance()
    {
        beginTest ("outputDoesNotDependOnTheBlockSize");
        const auto x = fxTestNoise (6000);
        std::vector<float> reference;

        for (const auto block : { 512, 37, 1, 480 })
        {
            FxRig rig;
            *rig.fx().type = 2;
            *rig.fx().mix = 50.0f;
            rig.make (48000.0, 512);
            std::vector<float> y (x.size());
            rig.run (x, y, 0, (int) x.size(), block);

            if (reference.empty())
                reference = y;
            else
                expect (y == reference, "block " + juce::String (block) + " matches");
        }
    }

    void testSmoothedParams()
    {
        beginTest ("pValuesAreSmoothed20msAndNewEngineStartsAtTheTarget");
        const auto fs = 48000.0;
        FxRig rig;
        *rig.fx().type = 4;
        rig.make (fs, 512);
        rig.slot->setBpm (123.0);
        const auto x = fxTestNoise (20000);
        std::vector<float> y (x.size());
        rig.run (x, y, 0, 640, 32);
        expectEquals (fxTestProbeLog.last[0], rig.fx().p[0]->get());
        expectEquals (fxTestProbeLog.bpm, 123.0);

        const auto start = rig.fx().p[0]->get();
        *rig.fx().p[0] = 1.0f;
        rig.run (x, y, 640, 640 + 480, 32);   // 10 ms
        const auto mid = fxTestProbeLog.last[0];
        expectWithinAbsoluteError (mid, start + 0.5f * (1.0f - start), 0.04f);
        rig.run (x, y, 640 + 480, 640 + 1100, 32);
        expectEquals (fxTestProbeLog.last[0], 1.0f);

        *rig.fx().type = 0;   // away and back: the probe is rebuilt from reset() and must start at p = 1, not mid-glide
        *rig.fx().p[0] = 0.0f;
        rig.run (x, y, 1740, 1740 + 2000, 32);
        *rig.fx().p[0] = 1.0f;
        *rig.fx().type = 4;
        rig.run (x, y, 3740, 3740 + 64, 32);
        expectEquals (fxTestProbeLog.first[0], 1.0f);
    }

    void testNewEngineInputFadesIn()
    {
        beginTest ("aTypeChangeFeedsTheNewEngineAnInputThatFadesIn");   // a freshly reset engine never sees a step
        const auto fs = 48000.0;
        FxRig rig;
        rig.make (fs, 512);
        const auto n = fxTestSamples (0.020, fs);
        std::vector<float> x ((size_t) (500 + 3 * n), 1.0f), y (x.size());
        rig.run (x, y, 0, 500, 100);
        *rig.fx().type = 7;   // the recorder
        rig.run (x, y, 500, (int) x.size(), 100);

        expect (fxTestRecordedCount >= 2 * n, "recorded " + juce::String (fxTestRecordedCount));
        double worst = 0.0;

        for (int k = 0; k < 2 * n && k < fxTestRecordedCount; ++k)
            worst = juce::jmax (worst, std::abs ((double) fxTestRecorded[(size_t) k] - fxTestShape (k, n)));

        expect (worst < 1e-5, "new engine's input follows the fade: worst " + juce::String (worst));
        double out = 0.0;   // the output is still a full-level crossfade (unity -> unity reads 1 throughout)

        for (int i = 500; i < (int) y.size(); ++i)
            out = juce::jmax (out, std::abs ((double) y[(size_t) i] - 1.0));

        expect (out < 1e-5, "unity to unity stays at 1: " + juce::String (out));
    }

    /** Spec 4: "crossfade from the old engine to the freshly reset new engine". A level-dependent kind (compressor,
        drive, limiter) gets the full input and its output follows the 20 ms raised cosine; its first samples
        would otherwise be make-up gain on an empty detector, a ~3 ms onset (C1 EQ>Compressor read -59.4). */
    void testLevelDependentKindFadesItsOutput()
    {
        beginTest ("aLevelDependentKindGetsTheFullInputAndItsOutputFades");
        const auto fs = 48000.0;
        FxRig rig;
        rig.make (fs, 512);
        const auto n = fxTestSamples (0.020, fs);
        std::vector<float> x ((size_t) (4000 + 3 * n), 1.0f), y (x.size());
        *rig.fx().type = 1;   // Zero: only the new engine is heard after the switch
        rig.run (x, y, 0, 4000, 100);
        *rig.fx().type = 6;   // Constant, flagged level-dependent
        rig.run (x, y, 4000, (int) x.size(), 100);

        double worst = 0.0;

        for (int i = 0; i < 3 * n; ++i)
            worst = juce::jmax (worst, std::abs ((double) y[(size_t) (4000 + i)] - 0.5 * fxTestShape (i, n)));

        expect (worst < 1e-5, "output = 0.5 x the raised cosine: worst " + juce::String (worst) + ", first sample " + juce::String (y[4000]));

        const bool expected[] = { false, true, false, false, false, false, true, true };   // Compressor, Drive, Limiter

        for (int v = 0; v < 8; ++v)
            expect (dspcore::findKind (v)->levelDependent == expected[v], juce::String (dspcore::findKind (v)->name) + " levelDependent");
    }

    void testParamsEverySampleWhileMoving()
    {
        beginTest ("pValuesReachTheEngineEverySampleWhileTheyMoveAndEvery32WhenStill");   // spec 1, amendment 10 C(ii)
        const auto fs = 48000.0;
        FxRig rig;
        *rig.fx().type = 4;
        rig.make (fs, 512);
        const auto x = fxTestNoise (8000);
        std::vector<float> y (x.size());
        rig.run (x, y, 0, 2048, 64);

        auto callsIn = [&] (int from)
        {
            const auto before = fxTestProbeLog.calls;
            rig.run (x, y, from, from + 64, 64);
            return fxTestProbeLog.calls - before;
        };

        expectEquals (callsIn (2048), 2);
        *rig.fx().p[0] = 1.0f;
        expectEquals (callsIn (2112), 64);
        rig.run (x, y, 2176, 4096, 64);   // 40 ms: the 20 ms glide is over
        expectEquals (callsIn (4096), 2);
    }
};

static FxSlotTests fxSlotTests;
