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
    constexpr int inputSynth1 = 2, inputSynth1PreFilter = 5, inputFx1 = 8;   // fx{n}_input choice indices (Parameters.cpp)

    juce::File routeKit (const char* name)
    {
        return juce::File (__FILE__).getParentDirectory().getChildFile ("../../samples/factory/kit").getChildFile (name);
    }

    struct RouteRig
    {
        /** Pads (a kick on pad 1) and the devices in `on`, nothing else; prepare() is the caller's. */
        explicit RouteRig (std::initializer_list<DeviceId> on)
        {
            juce::MessageManager::getInstance();   // this thread is the message thread
            refs = dspcore::addParameters (all);
            engine = std::make_unique<Engine> (refs, false);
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

        /** `total` samples in 64-sample blocks; note-ons at absolute samples; rebuildConnections() after each block;
            `between` (block index) runs before a block. Left channel. */
        std::vector<float> run (int total, const juce::MidiBuffer& midi, const std::function<void (int)>& between = {})
        {
            std::vector<float> out;

            for (int pos = 0, b = 0; pos < total; pos += routeBlock, ++b)
            {
                if (between)
                    between (b);

                const auto n = juce::jmin (routeBlock, total - pos);
                juce::AudioBuffer<float> audio (2, n);
                audio.clear();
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
    };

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

        RouteRig fx ({ DeviceId::synth1, DeviceId::fx1 });   // a device in a chain: Fx 1 takes synth 1
        fx.engine->prepare (routeFs, 512);
        fx.engine->setActive (DeviceId::fx1, false);
        fx.run (fade + 4 * routeBlock + 2 * 48 * 10, m);      // fade out, then the master dip for synth 1 -> master
        expect (! fx.engine->isActive (DeviceId::fx1));
        const auto after = fx.run (4800, juce::MidiBuffer {});
        expectGreaterThan (routePeak (after, 0, after.size()), 0.01f, "synth 1 reaches the master again once Fx 1 is gone");
    }

    void testMoveDipsTheMaster()
    {
        beginTest ("a move dips the master (spec 4): 10 ms out, rewired while silent, 10 ms in; gap <= 50 ms; no step");
        constexpr int moveBlock = 150, total = 19200;
        const auto moveAt = (size_t) (moveBlock * routeBlock), dip = (size_t) std::lround (0.010 * routeFs);
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (2, 57, (juce::uint8) 110), 0);

        RouteRig rig ({ DeviceId::synth1, DeviceId::fx1 });   // Fx 1 at 5 takes synth 1; moved to 1, it hears nothing
        rig.engine->setActive (DeviceId::pads, false);
        rig.attenuate (0);
        rig.engine->prepare (routeFs, 512);
        const auto y = rig.run (total, m, [&rig] (int b) { if (b == moveBlock) rig.set (rig.refs.rack.fxPosition[0], 1); });

        size_t firstZero = 0, lastZero = 0;

        for (auto i = moveAt; i < (size_t) total; ++i)
            if (juce::exactlyEqual (y[i], 0.0f))
            {
                firstZero = firstZero == 0 ? i : firstZero;
                lastZero = i;
            }

        const auto gap = lastZero + dip - moveAt;   // from the dip's start to the end of its fade-in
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
};

static EngineRoutingTests engineRoutingTests;
