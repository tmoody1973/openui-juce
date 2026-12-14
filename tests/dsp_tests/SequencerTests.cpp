#include <dsp_core/dsp_core.h>

namespace
{
    using dspcore::Sequencer;
    using dspcore::SeqEvent;

    constexpr double seqTestFs = 48000.0;
    constexpr double seqTestBpm = 92.0;

    /** Parameters plus a prepared sequencer, with every pad-1 step at velocity 100. */
    struct SeqRig
    {
        SeqRig()
        {
            refs = dspcore::addParameters (all);
            seq = std::make_unique<Sequencer> (refs.seq);
            seq->prepare (seqTestFs);
            Sequencer::Pattern p;
            p.fill (100);
            seq->setPattern (0, p);
        }

        void set (juce::RangedAudioParameter* p, float plain) { p->setValueNotifyingHost (p->convertTo0to1 (plain)); }

        /** Runs one block of n samples and returns its events. */
        std::vector<SeqEvent> block (int n)
        {
            std::vector<SeqEvent> out;
            seq->beginBlock (n);
            SeqEvent e;

            while (seq->next (n, e))
                out.push_back (e);

            seq->endBlock();
            return out;
        }

        /** One block with the host playing at `ppq` (92 BPM). */
        std::vector<SeqEvent> host (double ppq, int n)
        {
            seq->clock().setHost (ppq, seqTestBpm, true);
            return block (n);
        }

        /** Note repeat at seq_repeat choice `rateIndex`, swing 75%, seq_play off: pad 1 held at velocity 90 from
            sample 100. Returns the absolute samples of the repeats before `until`. */
        std::vector<int64_t> repeats (int rateIndex, int64_t until)
        {
            set (refs.seq.swing, 75.0f);
            set (refs.seq.repeat, (float) rateIndex);
            std::vector<int64_t> out;
            SeqEvent e;
            seq->beginBlock (512);

            while (seq->next (100, e)) {}

            seq->press (0, 90, 100);

            while (seq->next (512, e))
                if (e.step < 0 && e.velocity == 90)
                    out.push_back (e.sample);

            seq->endBlock();

            for (int64_t pos = 512; pos < until; pos += 512)
                for (auto& r : block (512))
                    if (r.step < 0 && r.velocity == 90 && pos + r.sample < until)
                        out.push_back (pos + r.sample);

            return out;
        }

        static double ppqAt (int64_t sample) { return (double) sample * seqTestBpm / (60.0 * seqTestFs); }

        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        dspcore::ParamRefs refs;
        std::unique_ptr<Sequencer> seq;
    };
}

class SequencerTests final : public juce::UnitTest
{
public:
    SequencerTests() : juce::UnitTest ("Sequencer", "dsp_core") {}

    void runTest() override
    {
        beginTest ("swingOnset: spec 3.4 worked example, 92 BPM, 48 kHz, start 0");
        {
            const double swings[] = { 50.0, 58.0, 66.67, 75.0 };
            const int64_t step2[] = { 7826, 9078, 10435, 11739 };
            const int64_t step4[] = { 23478, 24730, 26087, 27391 };

            for (int i = 0; i < 4; ++i)
            {
                expectEquals ((juce::int64) dspcore::swingOnset (2, seqTestFs, seqTestBpm, swings[i], 0), (juce::int64) step2[i]);
                expectEquals ((juce::int64) dspcore::swingOnset (4, seqTestFs, seqTestBpm, swings[i], 0), (juce::int64) step4[i]);
            }

            expectEquals ((juce::int64) dspcore::swingOnset (3, seqTestFs, seqTestBpm, 75.0, 0), (juce::int64) 15652);   // odd: round(2 T16)
            expectEquals ((juce::int64) dspcore::swingOnset (1, seqTestFs, seqTestBpm, 75.0, 1000), (juce::int64) 1000);
        }

        beginTest ("swingOnset rounds halves up (spec 3.4: \"Rounding is to the nearest sample, with halves rounding up\")");
        {
            // 44.1 kHz, 120 BPM: T16 = 44100 x 60 / 480 = 5512.5 exactly. Step 2, straight: round(5512.5) = 5513
            // (half to even would give 5512).
            expectEquals ((juce::int64) dspcore::swingOnset (2, 44100.0, 120.0, 50.0, 0), (juce::int64) 5513);

            // 44.1 kHz, 100 BPM, 75%: T16 = 44100 x 60 / 400 = 6615; offset = (2 x 0.75 - 1) x 6615 = 3307.5.
            // Step 2: round(6615 + 3307.5) = round(9922.5) = 9923 (half to even would give 9922). All exact in binary.
            expectEquals ((juce::int64) dspcore::swingOnset (2, 44100.0, 100.0, 75.0, 0), (juce::int64) 9923);
        }

        beginTest ("internal clock: steps land on swingOnset, block boundaries do not matter");
        {
            SeqRig rig;
            rig.set (rig.refs.seq.swing, 58.0f);
            rig.set (rig.refs.seq.play, 1.0f);
            std::vector<int64_t> onsets;

            for (int64_t pos = 0; pos < 30000; pos += 333)
                for (auto& e : rig.block (333))
                    onsets.push_back (pos + e.sample);

            expect (onsets == std::vector<int64_t> { 0, 9078, 15652, 24730 }, "onsets 0, 9078, 15652, 24730");
            expectEquals (rig.seq->currentBpm(), seqTestBpm);
        }

        beginTest ("tempo change applies at the next 16th, swing at the next pair, length at the next bar");
        {
            SeqRig tempo;
            tempo.set (tempo.refs.seq.play, 1.0f);
            tempo.block (512);
            tempo.set (tempo.refs.seq.tempo, 120.0f);   // mid step 1: step 2 keeps 92 BPM, then 6000-sample 16ths
            std::vector<int64_t> onsets { 0 };

            for (int64_t pos = 512; pos < 20000; pos += 512)
                for (auto& e : tempo.block (512))
                    onsets.push_back (pos + e.sample);

            expect (onsets == std::vector<int64_t> { 0, 7826, 13826, 19826 }, "onsets 0, 7826, 13826, 19826");
            expectEquals (tempo.seq->currentBpm(), 120.0);

            SeqRig swing;
            swing.set (swing.refs.seq.play, 1.0f);
            swing.block (512);
            swing.set (swing.refs.seq.swing, 75.0f);    // mid pair 1-2: step 2 stays straight, step 4 swings
            onsets = { 0 };

            for (int64_t pos = 512; pos < 30000; pos += 512)
                for (auto& e : swing.block (512))
                    onsets.push_back (pos + e.sample);

            expect (onsets == std::vector<int64_t> { 0, 7826, 15652, 27391 }, "onsets 0, 7826, 15652, 27391");

            SeqRig length;
            length.set (length.refs.seq.play, 1.0f);
            auto steps = std::vector<int> { length.block (512).front().step };
            length.set (length.refs.seq.length, 4.0f);  // mid bar 1: bar 1 keeps 16 steps
            const auto t16 = dspcore::seqT16 (seqTestFs, seqTestBpm);

            for (int64_t pos = 512; pos < (int64_t) (20.5 * t16); pos += 512)   // through step 21 (index 20), not 22
                for (auto& e : length.block (512))
                    steps.push_back (e.step);

            expect (steps == std::vector<int> { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 0, 1, 2, 3, 0 },
                    "pattern index 0..15, then 0..3, 0");
        }

        beginTest ("host loop: ppq 16.0 -> 0.0 fires step 1 once at the jump, nothing else (Review Focus 4)");
        {
            SeqRig rig;
            constexpr int n = 512;
            const auto ppqPerBlock = n * seqTestBpm / (60.0 * seqTestFs);
            auto ppq = 16.0 - 40 * ppqPerBlock;

            for (int b = 0; b < 40; ++b, ppq += ppqPerBlock)
            {
                rig.seq->clock().setHost (ppq, seqTestBpm, true);
                rig.block (n);
            }

            rig.seq->clock().setHost (0.0, seqTestBpm, true);   // the host loops back
            const auto events = rig.block (n);

            expectEquals ((int) events.size(), 1);

            if (events.size() == 1)
            {
                expectEquals (events[0].sample, 0);
                expectEquals (events[0].pad, 0);
                expectEquals (events[0].step, 0);
                expectEquals (events[0].velocity, 100);
            }

            rig.seq->clock().setHost (ppqPerBlock, seqTestBpm, true);   // and plays on normally
            expect (rig.block (n).empty(), "no event in the next block");
        }

        beginTest ("host ppq jitters back 2 samples right after a step: the step plays once");
        {
            SeqRig rig;
            std::vector<int> steps;
            auto add = [&steps] (const std::vector<SeqEvent>& ev) { for (auto& e : ev) steps.push_back (e.step); };

            add (rig.host (0.0, 7827));                         // steps 1 (sample 0) and 2 (sample 7826, the last one)
            add (rig.host (SeqRig::ppqAt (7827 - 2), 512));     // the host reports 2 samples too early

            for (int64_t pos = 7827 + 512; pos < 16000; pos += 512)
                add (rig.host (SeqRig::ppqAt (pos), 512));      // back on time: 2 samples forward

            expect (steps == std::vector<int> { 0, 1, 2 }, "steps 1, 2, 3 once each");
        }

        beginTest ("host playing with a stalled ppq for 10 blocks: no events");
        {
            SeqRig rig;
            expectEquals ((int) rig.host (0.0, 512).size(), 1);
            int stalledEvents = 0;

            for (int b = 0; b < 10; ++b)
                stalledEvents += (int) rig.host (0.0, 512).size();

            expectEquals (stalledEvents, 0);
        }

        beginTest ("host locates forward by 3 steps: only the step at the new position");
        {
            SeqRig rig;
            rig.host (0.0, 512);
            const auto events = rig.host (0.75, 512);   // ppq 0.75 = step 4 (16th 3)
            expectEquals ((int) events.size(), 1);

            if (events.size() == 1)
            {
                expectEquals (events[0].sample, 0);
                expectEquals (events[0].step, 3);
            }
        }

        beginTest ("absurd host ppq (1e300, 9.3e18) counts as no host clock: the internal clock plays, no hang");
        {
            for (auto ppq : { 1.0e300, 9.3e18 })
            {
                SeqRig rig;
                rig.set (rig.refs.seq.play, 1.0f);
                std::vector<int64_t> onsets;

                for (int64_t pos = 0; pos < 30000; pos += 333)
                    for (auto& e : rig.host (ppq, 333))
                        onsets.push_back (pos + e.sample);

                expect (! rig.seq->clock().hostMode(), "not following the host");
                expect (onsets == std::vector<int64_t> { 0, 7826, 15652, 23478 }, "internal 92 BPM onsets");
            }
        }

        testHostOwnsPlayAndStop();

        beginTest ("note repeat rates (spec 3.4: \"Swing applies to 1/16 repeats only.\")");
        {
            // Swing 75%, T16 = 7826.087. Lines strictly after the press at sample 100 ("every later grid line").
            // 1/8: 2 T16 apart; its lines sit on odd (unswung) steps, so swing could not show here either way.
            expect (SeqRig().repeats (2, 32000) == std::vector<int64_t> { 15652, 31304 }, "1/8 unswung");
            // 1/32: T16 / 2 apart, unswung: line 2 is at 7826 (swung it would be 7826 + 3913 = 11739).
            expect (SeqRig().repeats (6, 16000) == std::vector<int64_t> { 3913, 7826, 11739, 15652 }, "1/32 unswung");
            // 1/16T: 2/3 T16 apart, unswung: round(5217.39), round(10434.78), round(15652.17).
            expect (SeqRig().repeats (5, 16000) == std::vector<int64_t> { 5217, 10435, 15652 }, "1/16T unswung");
            // 1/16 for contrast: swung, step 2 at round(7826.09 + 3913.04) = 11739.
            expect (SeqRig().repeats (4, 16000) == std::vector<int64_t> { 11739, 15652 }, "1/16 swung");
        }

        testLatestPatternWins();
    }

    /** Controller ruling (Task 14 final review, overturning ruling 3): when the host reports a transport, the host
        owns play and stop. Host stopped means no steps, whatever seq_play says. */
    void testHostOwnsPlayAndStop()
    {
        testHostStoppedNoSteps();
        testHostStopsMidway();
        testNoTransportPlaysInternal();
    }

    void testHostStoppedNoSteps()
    {
        beginTest ("host reports a stopped transport (ppq and BPM, not playing), seq_play on: no steps; note repeat still fires");
        SeqRig rig;
        rig.set (rig.refs.seq.play, 1.0f);
        rig.set (rig.refs.seq.repeat, 4.0f);   // 1/16
        int steps = 0, repeatHits = 0;

        for (int b = 0; b < 60; ++b)   // about 0.64 s: five 16ths at 92 BPM
        {
            rig.seq->clock().setHost (3.0, seqTestBpm, false);   // a stopped DAW keeps reporting its ppq

            if (b == 1)
                rig.seq->press (0, 90, 0);

            for (auto& e : rig.block (512))
                (e.step >= 0 ? steps : repeatHits) += 1;
        }

        expectEquals (steps, 0, "no pattern steps while the host is stopped");
        expectGreaterThan (repeatHits, 0, "a held pad still repeats (spec 3.4: the repeat uses the clock with seq_play off)");
    }

    void testHostStopsMidway()
    {
        beginTest ("host plays, then the host stops with seq_play on: no steps after the stop (it does not restart at step 1)");
        SeqRig rig;
        rig.set (rig.refs.seq.play, 1.0f);
        int64_t pos = 0;
        int before = 0, after = 0;

        for (; pos < 40000; pos += 512)
            before += (int) rig.host (SeqRig::ppqAt (pos), 512).size();

        const auto stoppedAt = SeqRig::ppqAt (pos);

        for (int b = 0; b < 100; ++b)   // about 1 s stopped: 6 steps would have played on the old internal clock
        {
            rig.seq->clock().setHost (stoppedAt, seqTestBpm, false);
            after += (int) rig.block (512).size();
        }

        expectGreaterThan (before, 0, "steps while the host played");
        expectEquals (after, 0, "no steps once the host stopped");
    }

    void testNoTransportPlaysInternal()
    {
        beginTest ("no transport reported (setHost with no ppq, not playing: a null or Standalone playhead), seq_play on: the internal clock plays");
        SeqRig rig;
        rig.set (rig.refs.seq.play, 1.0f);
        std::vector<int64_t> onsets;

        for (int64_t pos = 0; pos < 30000; pos += 512)
        {
            rig.seq->clock().setHost (std::nullopt, std::nullopt, false);

            for (auto& e : rig.block (512))
                onsets.push_back (pos + e.sample);
        }

        expect (onsets == std::vector<int64_t> { 0, 7826, 15652, 23478 }, "internal 92 BPM onsets");
    }

    /** Parked item 2e: patterns set while no audio runs are never lost; the last write per pad wins. */
    void testLatestPatternWins()
    {
        beginTest ("100 setPattern calls for one pad before prepare: after prepare and one block, the last one plays");
        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        const auto refs = dspcore::addParameters (all);
        Sequencer seq (refs.seq);

        for (int k = 0; k < 100; ++k)
        {
            Sequencer::Pattern p {};
            p[(size_t) (k % 16)] = (uint8_t) (k + 1);   // call k: one step, velocity k + 1
            expect (seq.setPattern (0, p), "call " + juce::String (k) + " accepted");
        }

        seq.prepare (seqTestFs);
        refs.seq.play->setValueNotifyingHost (1.0f);
        std::vector<SeqEvent> events;

        for (int pos = 0; pos < 125216; pos += 512)   // one bar at 92 BPM: 16 x 7826.09
        {
            seq.beginBlock (512);
            SeqEvent e;

            while (seq.next (512, e))
                events.push_back (e);

            seq.endBlock();
        }

        expectEquals ((int) events.size(), 1);
        expect (! events.empty() && events[0].step == 99 % 16 && events[0].velocity == 100, "the 100th pattern plays");
    }
};

static SequencerTests sequencerTests;
