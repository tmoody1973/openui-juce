#include <dsp_core/dsp_core.h>

#include <cmath>

// Rack level 2 (spec 2.4, design S-R): the audio follows positions, fx{n}_input and the active set; switching fades
// per spec 4. No message loop here: each test calls rebuildConnections() after every block, as the processor's timer would.
namespace
{
    using dspcore::DeviceId;
    using dspcore::Engine;

    constexpr double routeFs = 48000.0;
    constexpr int routeBlock = 64;
    constexpr int inputPads = 1, inputSynth1 = 2, inputSynth1PreFilter = 5, inputFx1 = 8;   // fx{n}_input choice indices (Parameters.cpp)

    juce::File routeKit (const char* name)
    {
        return juce::File (__FILE__).getParentDirectory().getChildFile ("../../samples/factory/kit").getChildFile (name);
    }

    struct RouteRig
    {
        /** Pads (a kick on pad 1) and the devices in `on`, nothing else; prepare() is the caller's. */
        explicit RouteRig (std::initializer_list<DeviceId> on, bool effect = false)
        {
            juce::MessageManager::getInstance();   // this thread is the message thread
            refs = dspcore::addParameters (all);
            engine = std::make_unique<Engine> (refs, effect);
            engine->loadFile (0, routeKit ("kick_punch.wav"));   // 0.38 s: over before the synth note
            engine->setActive (DeviceId::synth1, false);

            for (auto id : on)
                engine->setActive (id, true);
        }

        void set (juce::RangedAudioParameter* p, float plain) { p->setValueNotifyingHost (p->convertTo0to1 (plain)); }

        /** EQ at -18 dB in all three bands, spread over the spectrum (spec 3.3.1): at least 9 dB down everywhere. */
        void attenuate (int fx)
        {
            auto& p = refs.fx[(size_t) fx].p;
            p[0]->setValueNotifyingHost (0.0f);   // low shelf -18 dB
            p[1]->setValueNotifyingHost (1.0f);   // at 500 Hz
            p[2]->setValueNotifyingHost (0.0f);   // bell -18 dB (at 1 kHz, its default)
            p[4]->setValueNotifyingHost (0.0f);   // high shelf -18 dB
            p[5]->setValueNotifyingHost (0.0f);   // at 2 kHz
        }

        /** `total` samples in `block`-sample blocks; note-ons at absolute samples; rebuildConnections() after each block;
            `between` (block index) runs before a block; `input` (if any) is the host input on both channels. Left channel. */
        std::vector<float> run (int total, const juce::MidiBuffer& midi, const std::function<void (int)>& between = {})
        {
            std::vector<float> out;

            for (int pos = 0, b = 0; pos < total; pos += block, ++b)
            {
                if (between)
                    between (b);

                const auto n = juce::jmin (block, total - pos);
                juce::AudioBuffer<float> audio (2, n);
                audio.clear();

                for (int ch = 0; ch < 2 && ! input.empty(); ++ch)
                    audio.copyFrom (ch, 0, input.data() + pos, n);

                juce::MidiBuffer chunk;
                chunk.addEvents (midi, pos, n, -pos);
                engine->process (audio, chunk, nullptr);
                out.insert (out.end(), audio.getReadPointer (0), audio.getReadPointer (0) + n);
                engine->rebuildConnections();
            }

            return out;
        }

        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        dspcore::ParamRefs refs;
        std::unique_ptr<Engine> engine;
        std::vector<float> input;
        int block = routeBlock;
    };

    /** The gains a raised-cosine fade of `n` samples from `from` to `to` gives (FadeShape.h, Amendment 11). */
    std::vector<float> routeFadeGains (float from, float to, int n)
    {
        dspcore::Fade f;
        f.snap (from);
        f.retarget (to, n);
        std::vector<float> g ((size_t) n);

        for (auto& v : g)
            v = f.next();

        return g;
    }

    /** A pad hit at 0, then a synth 1 note (channel 2, so only synth 1) at 0.5 s, 1 s long in all. */
    juce::MidiBuffer padThenSynth()
    {
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 120), 0);
        m.addEvent (juce::MidiMessage::noteOn (2, 60, (juce::uint8) 110), 24000);
        return m;
    }

    float routePeak (const std::vector<float>& x, size_t from, size_t to)
    {
        float peak = 0.0f;

        for (auto i = from; i < juce::jmin (to, x.size()); ++i)
            peak = std::max (peak, std::abs (x[i]));

        return peak;
    }

    float routeMaxDiff (const std::vector<float>& a, const std::vector<float>& b, size_t from, size_t to)
    {
        float d = 0.0f;

        for (auto i = from; i < juce::jmin (to, juce::jmin (a.size(), b.size())); ++i)
            d = std::max (d, std::abs (a[i] - b[i]));

        return d;
    }

    float routeMaxStep (const std::vector<float>& x, size_t from, size_t to)
    {
        float s = 0.0f;

        for (auto i = juce::jmax ((size_t) 1, from); i < juce::jmin (to, x.size()); ++i)
            s = std::max (s, std::abs (x[i] - x[i - 1]));

        return s;
    }

    constexpr size_t padPart = 24000, routeTotal = 48000;
}

class EngineRoutingTests final : public juce::UnitTest
{
public:
    EngineRoutingTests() : juce::UnitTest ("Engine routing", "dsp_core") {}

    void runTest() override
    {
        testEffectAfterPads();
        testAutoTakesNearestAbove();
        testEqualPositionsOrderByIndex();
        testSameInputLowerPositionWins();
        testLoopRefused();
        testPreFilterInput();
        testDeactivateFades();
        testMoveDipsTheMaster();
        testLatencyFollowsTheRouting();
        testSourceBypass();
        testRemovedDeviceIsReset();
        testInputHeadsTheRack();
        testNotInTheRack();
        testNamedInputBeatsAuto();
        testTwoNamedOnPads();
        testAutoChainLoopRefused();
    }

private:
    /** The pads and synth 1 with nothing else; the reference the routed renders are compared with. */
    std::vector<float> dryReference()
    {
        RouteRig dry ({ DeviceId::synth1 });
        dry.engine->prepare (routeFs, 512);
        return dry.run ((int) routeTotal, padThenSynth());
    }

    void testEffectAfterPads()
    {
        beginTest ("effect after the pads processes them (Auto, position 2); the synth after it does not pass through it");
        RouteRig rig ({ DeviceId::synth1, DeviceId::fx1 });
        rig.set (rig.refs.rack.padsPosition, 1);
        rig.set (rig.refs.rack.fxPosition[0], 2);
        rig.set (rig.refs.rack.synthPosition[0], 3);
        rig.attenuate (0);
        rig.engine->prepare (routeFs, 512);
        const auto y = rig.run ((int) routeTotal, padThenSynth());
        const auto ref = dryReference();

        const auto padRatio = routePeak (y, 0, padPart) / routePeak (ref, 0, padPart);
        logMessage ("pads through Fx 1 at " + juce::String (juce::Decibels::gainToDecibels (padRatio), 1) + " dB");
        expectGreaterThan (routePeak (ref, 0, padPart), 0.05f, "the pad sounds");
        expectLessThan (padRatio, 0.35f, "the pads go through Fx 1 (EQ at -18 dB)");
        expectGreaterThan (padRatio, 0.0f, "and are not silenced");
        expectLessOrEqual (routeMaxDiff (y, ref, padPart, routeTotal), 1.0e-6f, "synth 1 below Fx 1 reaches the master untouched");
        expect (rig.engine->routingDiagnostics().isEmpty(), rig.engine->routingDiagnostics().joinIntoString (" | "));
    }

    void testAutoTakesNearestAbove()
    {
        beginTest ("Auto takes the nearest device above: Fx 1 at position 3 takes synth 1 (2), not the pads (1)");
        RouteRig rig ({ DeviceId::synth1, DeviceId::fx1 });
        rig.set (rig.refs.rack.padsPosition, 1);
        rig.set (rig.refs.rack.synthPosition[0], 2);
        rig.set (rig.refs.rack.fxPosition[0], 3);
        rig.attenuate (0);
        rig.engine->prepare (routeFs, 512);
        const auto y = rig.run ((int) routeTotal, padThenSynth());
        const auto ref = dryReference();

        expectLessOrEqual (routeMaxDiff (y, ref, 0, padPart), 1.0e-6f, "the pads reach the master untouched");
        expectLessThan (routePeak (y, padPart, routeTotal) / routePeak (ref, padPart, routeTotal), 0.35f, "synth 1 goes through Fx 1");
    }

    void testEqualPositionsOrderByIndex()
    {
        beginTest ("equal positions order by device index: synth 1 and Fx 1 both at 2, so Fx 1 is below synth 1 and takes it");
        RouteRig rig ({ DeviceId::synth1, DeviceId::fx1 });
        rig.set (rig.refs.rack.padsPosition, 1);
        rig.set (rig.refs.rack.synthPosition[0], 2);
        rig.set (rig.refs.rack.fxPosition[0], 2);
        rig.attenuate (0);
        rig.engine->prepare (routeFs, 512);
        const auto y = rig.run ((int) routeTotal, padThenSynth());
        const auto ref = dryReference();

        expectLessOrEqual (routeMaxDiff (y, ref, 0, padPart), 1.0e-6f, "the pads reach the master untouched");
        expectLessThan (routePeak (y, padPart, routeTotal) / routePeak (ref, padPart, routeTotal), 0.35f, "synth 1 goes through Fx 1");
    }

    void testSameInputLowerPositionWins()
    {
        for (const bool fx5First : { false, true })
        {
            beginTest (fx5First ? "same input: lower position wins (Fx 5 at 3 over Fx 3 at 7); Fx 3 gets silence and a diagnostic"
                                : "same input: lower position wins (Fx 3 at 7 over Fx 5 at 9); Fx 5 gets silence and a diagnostic");
            RouteRig rig ({ DeviceId::synth1, DeviceId::fx3, DeviceId::fx5 });
            rig.set (rig.refs.rack.fxPosition[2], 7);
            rig.set (rig.refs.rack.fxPosition[4], fx5First ? 3 : 9);
            rig.set (rig.refs.fx[2].input, inputSynth1);
            rig.set (rig.refs.fx[4].input, inputSynth1);
            rig.attenuate (2);   // only Fx 3 attenuates: the synth is quieter exactly when Fx 3 has it
            rig.set (rig.refs.fx[4].mix, 0.0f);   // Fx 5 passes its input exactly (dry only)
            rig.engine->prepare (routeFs, 512);
            const auto y = rig.run ((int) routeTotal, padThenSynth());
            const auto ref = dryReference();
            const auto ratio = routePeak (y, padPart, routeTotal) / routePeak (ref, padPart, routeTotal);

            expectEquals (rig.engine->routingDiagnostics().joinIntoString (" | "),
                          juce::String (fx5First ? "Fx 5 and Fx 3 both take Synth 1; Fx 3 gets silence."
                                                 : "Fx 3 and Fx 5 both take Synth 1; Fx 5 gets silence."));

            if (fx5First)
                expectLessOrEqual (routeMaxDiff (y, ref, padPart, routeTotal), 1.0e-6f, "Fx 5 (unity EQ) has synth 1; Fx 3 hears nothing");
            else
                expectLessThan (ratio, 0.35f, "Fx 3 has synth 1");

            expectLessOrEqual (routeMaxDiff (y, ref, 0, padPart), 1.0e-6f, "the pads are untouched either way");
        }
    }

    void testLoopRefused()
    {
        beginTest ("an input that would make a loop is refused: Fx 2 taking Fx 1 while Fx 1 takes Fx 2; and Fx 3 taking itself");
        RouteRig rig ({ DeviceId::synth1, DeviceId::fx1, DeviceId::fx2, DeviceId::fx3 });
        rig.set (rig.refs.fx[0].input, inputFx1 + 1);   // Fx 1 takes Fx 2
        rig.set (rig.refs.fx[1].input, inputFx1);       // Fx 2 takes Fx 1: a loop
        rig.set (rig.refs.fx[2].input, inputFx1 + 2);   // Fx 3 takes Fx 3
        rig.engine->prepare (routeFs, 512);
        const auto y = rig.run ((int) routeTotal, padThenSynth());
        const auto ref = dryReference();

        expectEquals (rig.engine->routingDiagnostics().joinIntoString (" | "),
                      juce::String ("Fx 2 taking Fx 1 would make a loop; Fx 2 gets silence. | "
                                    "Fx 3 taking Fx 3 would make a loop; Fx 3 gets silence."));
        expectLessOrEqual (routeMaxDiff (y, ref, 0, routeTotal), 1.0e-6f,
                           "nothing takes the pads or synth 1, so they reach the master; the refused effects add silence");
    }

    /** Synth 1 alone at `cutoff`, saw note 69, with or without Fx 1 (mix 0: its output is exactly its input) on the
        pre-filter tap. */
    std::vector<float> preFilterRender (float cutoff, bool withFx)
    {
        RouteRig rig ({ DeviceId::synth1 });
        rig.engine->setActive (DeviceId::pads, false);

        if (withFx)
            rig.engine->setActive (DeviceId::fx1, true);

        rig.set (rig.refs.synth[0].cutoff, cutoff);
        rig.set (rig.refs.fx[0].input, inputSynth1PreFilter);
        rig.set (rig.refs.fx[0].mix, 0.0f);
        rig.engine->prepare (routeFs, 512);
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (2, 69, (juce::uint8) 110), 0);
        return rig.run (24000, m);
    }

    void testPreFilterInput()
    {
        beginTest ("pre-filter input feeds the effect the unfiltered synth and the filtered synth still reaches the master");
        const auto dullA = preFilterRender (300.0f, false), bothA = preFilterRender (300.0f, true);
        const auto dullB = preFilterRender (2000.0f, false), bothB = preFilterRender (2000.0f, true);
        std::vector<float> tapA (dullA.size()), tapB (dullB.size());

        for (size_t i = 0; i < tapA.size(); ++i)
        {
            tapA[i] = bothA[i] - dullA[i];
            tapB[i] = bothB[i] - dullB[i];
        }

        // Output = filtered synth + the effect's copy of the tap. The tap does not depend on the cutoff, the filtered part does.
        expectGreaterThan (routeMaxDiff (dullA, dullB, 0, dullA.size()), 0.05f, "the cutoff changes the filtered synth");
        expectGreaterThan (routePeak (tapA, 0, tapA.size()), 0.05f, "the effect adds the tap");
        expectLessOrEqual (routeMaxDiff (tapA, tapB, 0, tapA.size()), 1.0e-5f, "what the effect adds is the same at both cutoffs: pre-filter");
        expectGreaterThan (routePeak (dullA, 0, dullA.size()), 0.01f, "the filtered synth reaches the master on its own");
    }

    void testDeactivateFades()
    {
        beginTest ("deactivate fades over 20 ms (raised cosine, no step), exactly 0 after, then the device is disconnected");
        constexpr int offBlock = 150, total = 16000;   // switched off before the block at 9600 samples
        const auto offAt = (size_t) (offBlock * routeBlock), fade = (size_t) std::lround (0.020 * routeFs);
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (2, 57, (juce::uint8) 110), 0);   // held: the voice keeps running

        RouteRig on ({ DeviceId::synth1 }), off ({ DeviceId::synth1 });
        on.engine->prepare (routeFs, 512);
        off.engine->prepare (routeFs, 512);
        const auto ref = on.run (total, m);
        const auto y = off.run (total, m, [&off] (int b) { if (b == offBlock) off.engine->setActive (DeviceId::synth1, false); });
        const auto at = offAt + (size_t) off.engine->latencySamples();   // the switch reaches the output after L_lim

        expectLessOrEqual (routeMaxDiff (y, ref, 0, at), 0.0f, "unchanged before the switch");
        expectGreaterThan (std::abs (y[at + fade / 2]), 0.0f, "still sounding halfway: a fade, not a cut");
        expectEquals (routePeak (y, at + fade, (size_t) total), 0.0f, "silent from 20 ms on");
        expectGreaterThan (routePeak (y, at + fade - 48, at + fade), 0.0f, "and not before the last millisecond");
        const auto steady = routeMaxStep (ref, at - 4800, at + fade);
        const auto during = routeMaxStep (y, at, at + fade + 1);
        logMessage ("largest step during the fade " + juce::String (during) + ", steady " + juce::String (steady));
        expectLessOrEqual (during, steady * 1.01f, "no step larger than the steady signal's own");

        RouteRig fx ({ DeviceId::synth1, DeviceId::fx1 });   // a device in a chain: Fx 1 (EQ at -18 dB) takes synth 1
        fx.attenuate (0);
        fx.engine->prepare (routeFs, 512);
        const auto through = fx.run (9600, m);
        fx.engine->setActive (DeviceId::fx1, false);
        fx.run ((int) fade + 4 * routeBlock + 2 * 48 * 10, juce::MidiBuffer {});   // fade out, then the master dip for synth 1 -> master
        const auto after = fx.run (4800, juce::MidiBuffer {});
        const auto ratio = routePeak (after, 0, after.size()) / routePeak (through, 9600 - 4800, 9600);
        logMessage ("synth 1 after Fx 1 is removed: " + juce::String (juce::Decibels::gainToDecibels (ratio), 1) + " dB against through Fx 1");
        expectGreaterThan (ratio, 2.0f, "the removed Fx 1 (-18 dB) is out of the path: synth 1 reaches the master directly");
    }

    void testMoveDipsTheMaster()
    {
        for (const int block : { 64, 512, 1024 })
            testMoveDipsTheMaster (block);
    }

    void testMoveDipsTheMaster (int block)
    {
        beginTest ("a move dips the master (spec 4): 10 ms out, rewired while silent, 10 ms in; gap <= 50 ms; no step; "
                   + juce::String (block) + "-sample blocks");
        const int moveBlock = (9600 + block - 1) / block, total = moveBlock * block + 9600;
        const auto moveAt = (size_t) (moveBlock * block), dip = (size_t) std::lround (0.010 * routeFs);
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (2, 57, (juce::uint8) 110), 0);

        RouteRig rig ({ DeviceId::synth1, DeviceId::fx1 });   // Fx 1 at 5 takes synth 1; moved to 1, it hears nothing
        rig.block = block;
        rig.engine->setActive (DeviceId::pads, false);
        rig.attenuate (0);
        rig.engine->prepare (routeFs, juce::jmax (512, block));
        const auto y = rig.run (total, m, [&rig, moveBlock] (int b) { if (b == moveBlock) rig.set (rig.refs.rack.fxPosition[0], 1); });

        size_t firstZero = 0, lastZero = 0;

        for (auto i = moveAt; i < (size_t) total; ++i)
            if (juce::exactlyEqual (y[i], 0.0f))
            {
                firstZero = firstZero == 0 ? i : firstZero;
                lastZero = i;
            }

        // From the start of the fade-out (its last sample is the first exact zero) to the end of the fade-in (its first
        // sample follows the last zero), in output time: the rig's own wait for its next rebuild call is not the dip's.
        const auto gap = (lastZero + dip) - (firstZero + 1 - dip);
        logMessage ("dip: silent " + juce::String ((int) firstZero - (int) moveAt) + " .. " + juce::String ((int) lastZero - (int) moveAt)
                    + " samples after the move; gap " + juce::String ((double) gap / 48.0, 2) + " ms; diagnostics: "
                    + rig.engine->routingDiagnostics().joinIntoString (" | "));
        expect (firstZero > 0, "the output dips to silence");
        expectGreaterOrEqual ((int) (firstZero - moveAt), (int) dip, "after a 10 ms fade-out, not a cut");
        expectLessOrEqual ((double) gap / routeFs, 0.050, "gap <= 50 ms");
        expectEquals (rig.engine->routingDiagnostics().joinIntoString (" | "), juce::String ("Fx 1 has no device above it; Fx 1 gets silence."));
        // The signal's own largest step, attenuated before and full after: the dip must not add a larger one.
        const auto steady = juce::jmax (routeMaxStep (y, moveAt - 4800, moveAt), routeMaxStep (y, lastZero + 2 * dip, (size_t) total));
        expectLessOrEqual (routeMaxStep (y, moveAt, lastZero + dip + 1), steady * 1.01f, "no step larger than the signal's own");
        expectLessOrEqual ((int) (firstZero + 1 - dip - moveAt), block + rig.engine->latencySamples() + 1,
                           "the dip starts in the block after the move (the rig rewires after each block), L_lim later at the output");
        expectGreaterThan (routePeak (y, (size_t) total - 2400, (size_t) total) / routePeak (y, moveAt - 2400, moveAt), 2.0f,
                           "synth 1 no longer goes through the -18 dB EQ");
    }

    void testLatencyFollowsTheRouting()
    {
        beginTest ("latency re-reported after rebuild: Drive (L_os) after synth 1 adds to L_lim; removed, it goes back");
        RouteRig rig ({ DeviceId::synth1 });
        rig.set (rig.refs.fx[0].type, 6.0f);   // Drive (FxKind.h)
        rig.engine->prepare (routeFs, 512);
        const auto lLim = rig.engine->latencySamples();

        dspcore::FxSlot drive (rig.refs.fx[0]);
        drive.prepare (routeFs, 512);
        expectGreaterThan (drive.latencySamples(), 0, "Drive has latency");

        rig.engine->setActive (DeviceId::fx1, true);
        rig.run (9600, juce::MidiBuffer {});
        expectEquals (rig.engine->latencySamples(), lLim + drive.latencySamples(), "L_lim + L_os once Fx 1 is in the path");

        rig.engine->setActive (DeviceId::fx1, false);
        rig.run (9600, juce::MidiBuffer {});
        expectEquals (rig.engine->latencySamples(), lLim, "L_lim again once it is gone");
    }

    /** Spec 4: a source's bypass is a 10 ms raised cosine to exactly 0 on every output it has (the filtered path and
        the pre-filter tap), once (Amendment 11, not its square); the voices keep running, so un-bypass resumes the note. */
    void testSourceBypass()
    {
        beginTest ("synth bypass: 10 ms raised cosine to exactly 0, the pre-filter tap too; un-bypass resumes the held note");
        constexpr int offBlock = 150, onBlock = 300, total = 28800;
        const auto n = (int) std::lround (0.010 * routeFs);
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (2, 57, (juce::uint8) 110), 0);   // held throughout

        const auto bypassAt = [] (RouteRig& rig)
        {
            return [&rig] (int b)
            {
                if (b == offBlock) rig.set (rig.refs.rack.synthBypass[0], 1.0f);
                if (b == onBlock)  rig.set (rig.refs.rack.synthBypass[0], 0.0f);
            };
        };

        RouteRig plain ({ DeviceId::synth1 }), bypassed ({ DeviceId::synth1 });
        plain.engine->prepare (routeFs, 512);
        bypassed.engine->prepare (routeFs, 512);
        const auto ref = plain.run (total, m);
        const auto y = bypassed.run (total, m, bypassAt (bypassed));
        const auto lat = (size_t) bypassed.engine->latencySamples();
        const auto off = (size_t) (offBlock * routeBlock) + lat, on = (size_t) (onBlock * routeBlock) + lat;

        expectLessOrEqual (routeMaxDiff (y, ref, 0, off), 0.0f, "unchanged before the bypass");
        const auto down = routeFadeGains (1.0f, 0.0f, n), up = routeFadeGains (0.0f, 1.0f, n);
        float worstDown = 0.0f, worstUp = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            worstDown = std::max (worstDown, std::abs (y[off + (size_t) i] - ref[off + (size_t) i] * down[(size_t) i]));
            worstUp = std::max (worstUp, std::abs (y[on + (size_t) i] - ref[on + (size_t) i] * up[(size_t) i]));
        }

        logMessage ("bypass fade against the raised cosine: out " + juce::String (worstDown) + ", in " + juce::String (worstUp)
                    + "; signal peak " + juce::String (routePeak (ref, off, off + (size_t) n)));
        expectLessOrEqual (worstDown, 1.0e-6f, "fade-out = the held note x one raised cosine of 10 ms");
        expectEquals (routePeak (y, off + (size_t) n, on), 0.0f, "exactly 0 while bypassed");
        expectLessOrEqual (worstUp, 1.0e-6f, "fade-in = the note x one raised cosine");
        expectLessOrEqual (routeMaxDiff (y, ref, on + (size_t) n, (size_t) total), 1.0e-6f,
                           "after un-bypass the note is where it would have been: the voices kept running");

        RouteRig tap ({ DeviceId::synth1, DeviceId::fx1 });   // Fx 1 takes synth 1's pre-filter tap
        tap.set (tap.refs.fx[0].input, (float) inputSynth1PreFilter);
        tap.set (tap.refs.fx[0].mix, 0.0f);   // Fx 1 passes the tap itself (no EQ state of its own to ring on)
        tap.set (tap.refs.synth[0].cutoff, 300.0f);
        tap.engine->prepare (routeFs, 512);
        const auto t = tap.run (total, m, bypassAt (tap));
        RouteRig dull ({ DeviceId::synth1 });   // the filtered path alone
        dull.set (dull.refs.synth[0].cutoff, 300.0f);
        dull.engine->prepare (routeFs, 512);
        const auto d = dull.run (total, m);
        expectGreaterThan (routeMaxDiff (t, d, off - 4800, off), 0.05f, "the tap is heard before the bypass");
        expectEquals (routePeak (t, off + (size_t) n, on), 0.0f, "bypassed, the filtered path and the pre-filter tap are both silent");
        expectGreaterThan (routeMaxDiff (t, d, (size_t) total - 4800, (size_t) total), 0.05f, "the tap is back after un-bypass");
    }

    /** Spec 4: a removed device is disconnected after its fade, then reset, so adding it again starts clean. */
    void testRemovedDeviceIsReset()
    {
        beginTest ("a removed synth is reset after it is disconnected: added again, its old held note does not come back");
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (2, 57, (juce::uint8) 110), 0);   // held, never released
        RouteRig rig ({ DeviceId::synth1 });
        rig.engine->setActive (DeviceId::pads, false);
        rig.engine->prepare (routeFs, 512);
        const auto playing = rig.run (9600, m);
        expectGreaterThan (routePeak (playing, 4800, 9600), 0.05f, "the note sounds");

        rig.engine->setActive (DeviceId::synth1, false);
        rig.run (9600, juce::MidiBuffer {});   // fade out, disconnect, reset
        rig.engine->setActive (DeviceId::synth1, true);
        const auto back = rig.run (9600, juce::MidiBuffer {});
        expectEquals (routePeak (back, 0, back.size()), 0.0f, "added again with no new note: silence");
    }

    /** Spec 2.4: the effect target's input heads the rack (position 0), so Auto on the topmost effect takes it. */
    void testInputHeadsTheRack()
    {
        beginTest ("the host input heads the rack: Fx 1 at position 1 on Auto takes it, even with the pads also at 1");
        RouteRig rig ({ DeviceId::fx1 }, true);
        rig.set (rig.refs.rack.padsPosition, 1);
        rig.set (rig.refs.rack.fxPosition[0], 1);   // a tie with the pads goes by device index (pads first) above 0
        rig.engine->setActive (DeviceId::pads, false);
        rig.attenuate (0);
        rig.input.resize (9600);

        for (size_t i = 0; i < rig.input.size(); ++i)
            rig.input[i] = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 440.0 * (double) i / routeFs);

        rig.engine->prepare (routeFs, 512);
        const auto y = rig.run (9600, juce::MidiBuffer {});
        const auto ratio = routePeak (y, 4800, 9600) / 0.5f;
        logMessage ("input through Fx 1: " + juce::String (juce::Decibels::gainToDecibels (ratio), 1) + " dB");
        expectLessThan (ratio, 0.35f, "the input goes through Fx 1 (EQ at -18 dB)");
        expectGreaterThan (ratio, 0.01f, "and is heard");
        expect (rig.engine->routingDiagnostics().isEmpty(), rig.engine->routingDiagnostics().joinIntoString (" | "));
    }

    void testNotInTheRack()
    {
        beginTest ("an input naming a device that is not in the rack: silence and a plain diagnostic");
        RouteRig rig ({ DeviceId::synth1, DeviceId::fx1 });
        rig.set (rig.refs.fx[0].input, 4.0f);   // Synth 3, which is off
        rig.engine->prepare (routeFs, 512);
        rig.run (4 * routeBlock, juce::MidiBuffer {});
        expectEquals (rig.engine->routingDiagnostics().joinIntoString (" | "),
                      juce::String ("Fx 1 takes Synth 3, which is not in the rack; Fx 1 gets silence."));
    }

    /** Amendment 16's example: the named input is resolved first, so the Auto EQ goes in series after the reverb. */
    void testNamedInputBeatsAuto()
    {
        beginTest ("named input beats auto: pads, auto EQ at 3, reverb at 7 on Pads gives pads -> reverb -> EQ -> master, "
                   "no diagnostic, nothing silent");
        RouteRig rig ({ DeviceId::fx1, DeviceId::fx4 });
        rig.set (rig.refs.rack.padsPosition, 1);
        rig.set (rig.refs.rack.fxPosition[0], 3);   // Fx 1, the EQ, on Auto
        rig.set (rig.refs.rack.fxPosition[3], 7);   // Fx 4, the "reverb", names Pads
        rig.set (rig.refs.fx[3].input, inputPads);
        rig.set (rig.refs.fx[3].mix, 0.0f);         // Fx 4 passes its input exactly
        rig.attenuate (0);
        rig.engine->prepare (routeFs, 512);
        const auto y = rig.run ((int) padPart, padThenSynth());

        expect (rig.engine->routingDiagnostics().isEmpty(), rig.engine->routingDiagnostics().joinIntoString (" | "));
        expectEquals (rig.engine->effectHears (3).source, juce::String ("Pads"), "the reverb takes the pads");
        expectEquals (rig.engine->effectHears (0).source, juce::String ("Fx 4"), "the EQ takes the reverb's output");
        expect (rig.engine->effectHears (0).silence.isEmpty() && rig.engine->effectHears (3).silence.isEmpty(), "nothing is silent");

        const auto ref = dryReference();   // synth 1 is silent before padPart
        const auto ratio = routePeak (y, 0, padPart) / routePeak (ref, 0, padPart);
        expectLessThan (ratio, 0.35f, "the pads reach the master through the EQ");
        expectGreaterThan (ratio, 0.0f, "and are heard");
    }

    void testTwoNamedOnPads()
    {
        beginTest ("two named inputs on Pads: lower position wins, the other silent with a diagnostic");
        RouteRig rig ({ DeviceId::fx2, DeviceId::fx6 });
        rig.set (rig.refs.rack.fxPosition[1], 8);
        rig.set (rig.refs.rack.fxPosition[5], 4);
        rig.set (rig.refs.fx[1].input, inputPads);
        rig.set (rig.refs.fx[5].input, inputPads);
        rig.engine->prepare (routeFs, 512);
        rig.run (4 * routeBlock, juce::MidiBuffer {});

        expectEquals (rig.engine->routingDiagnostics().joinIntoString (" | "),
                      juce::String ("Fx 6 and Fx 2 both take Pads; Fx 2 gets silence."));
        expectEquals (rig.engine->effectHears (5).source, juce::String ("Pads"));
        expect (rig.engine->effectHears (1).source.isEmpty());
    }

    /** Fx 5 (3) names Fx 3 and Fx 6 (9) names Fx 5; Fx 3 (4) on Auto: its source, Fx 5, is taken, so it follows the chain
        to Fx 6, whose output feeds back into Fx 3. Refused. */
    void testAutoChainLoopRefused()
    {
        beginTest ("auto chaining that would loop is refused with silence and a diagnostic");
        RouteRig rig ({ DeviceId::fx3, DeviceId::fx5, DeviceId::fx6 });
        rig.set (rig.refs.rack.padsPosition, 1);
        rig.set (rig.refs.rack.fxPosition[4], 3);
        rig.set (rig.refs.rack.fxPosition[2], 4);
        rig.set (rig.refs.rack.fxPosition[5], 9);
        rig.set (rig.refs.fx[4].input, inputFx1 + 2);   // Fx 5 takes Fx 3
        rig.set (rig.refs.fx[5].input, inputFx1 + 4);   // Fx 6 takes Fx 5
        rig.engine->prepare (routeFs, 512);
        rig.run (4 * routeBlock, juce::MidiBuffer {});

        expectEquals (rig.engine->routingDiagnostics().joinIntoString (" | "),
                      juce::String ("Fx 3 taking Fx 6 would make a loop; Fx 3 gets silence."));
        expect (rig.engine->effectHears (2).source.isEmpty(), "Fx 3 gets silence");
    }
};

static EngineRoutingTests engineRoutingTests;
