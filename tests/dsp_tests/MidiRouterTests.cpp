#include <dsp_core/dsp_core.h>

// Spec 2.2 MIDI routing, every row; velocity-0 note-on and orphan note-off (Review Focus 5).
namespace
{
    using dspcore::MidiRouter;

    constexpr std::array<bool, dspcore::numSynths> routerNone { false, false, false };
    constexpr std::array<bool, dspcore::numSynths> routerAll { true, true, true };

    struct RouterEvent
    {
        int sample = 0, channel = 0, note = 0, velocity = 0;
        bool on = false;
        bool operator== (const RouterEvent&) const = default;
    };

    std::vector<RouterEvent> routerEvents (const juce::MidiBuffer& b)
    {
        std::vector<RouterEvent> out;

        for (const auto m : b)
        {
            const auto msg = m.getMessage();
            out.push_back ({ m.samplePosition, msg.getChannel(), msg.getNoteNumber(), msg.getVelocity(), msg.isNoteOn() });
        }

        return out;
    }

    /** Routes one note-on (velocity 100) at sample 10 and returns the router. */
    MidiRouter& routerOne (MidiRouter& r, int channel, int note, const std::array<bool, dspcore::numSynths>& active)
    {
        juce::MidiBuffer in;
        in.addEvent (juce::MidiMessage::noteOn (channel, note, (juce::uint8) 100), 10);
        r.route (in, 0, 512, active);
        return r;
    }

    /** Which outputs got the event: "P" for pads, "123" for synths, in that order. */
    juce::String routerWhere (const MidiRouter& r)
    {
        juce::String s;

        if (! r.pads().isEmpty())
            s << "P";

        for (int i = 0; i < dspcore::numSynths; ++i)
            if (! r.synth (i).isEmpty())
                s << juce::String (i + 1);

        return s;
    }

    /** A synth fed by the router, for the release tests. */
    struct RouterSynthRig
    {
        RouterSynthRig()
        {
            refs = dspcore::addParameters (all);
            synth = std::make_unique<dspcore::SynthDevice> (refs.synth[0]);
            synth->prepare (48000.0, 512);
            router.prepare();
        }

        /** Routes `in` (channel 1, synth 1 active) and renders `blocks` blocks of 512 into `out`. */
        void run (const juce::MidiBuffer& in, int blocks, std::vector<float>* out = nullptr)
        {
            for (int b = 0; b < blocks; ++b)
            {
                juce::AudioBuffer<float> audio (2, 512);
                router.route (b == 0 ? in : juce::MidiBuffer(), 0, 512, { true, false, false });
                synth->process (audio, router.synth (0));

                if (out != nullptr)
                    out->insert (out->end(), audio.getReadPointer (0), audio.getReadPointer (0) + 512);
            }
        }

        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        dspcore::ParamRefs refs;
        MidiRouter router;
        std::unique_ptr<dspcore::SynthDevice> synth;
    };

    juce::MidiBuffer routerNoteOn (int note) { juce::MidiBuffer b; b.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0); return b; }
}

class MidiRouterTests final : public juce::UnitTest
{
public:
    MidiRouterTests() : juce::UnitTest ("MIDI router", "dsp_core") {}

    void runTest() override
    {
        testChannelOne();
        testSynthChannels();
        testChannelTen();
        testOtherChannels();
        testOffsets();
        testNoteOffReachesEverySynth();
        testVelocityZeroReleases();
        testOrphanNoteOffIgnored();
    }

private:
    void testChannelOne()
    {
        beginTest ("channel 1: notes 36-51 go to the pads; other notes to every active synth only");
        MidiRouter r;
        r.prepare();

        routerOne (r, 1, 36, routerAll);
        expectEquals (routerWhere (r), juce::String ("P"));
        expect (routerEvents (r.pads()) == std::vector<RouterEvent> { { 10, 1, 36, 100, true } }, "note 36 is pad 1, unchanged");
        expectEquals (routerWhere (routerOne (r, 1, 51, routerAll)), juce::String ("P"));
        expectEquals (routerWhere (routerOne (r, 1, 35, routerAll)), juce::String ("123"));
        expectEquals (routerWhere (routerOne (r, 1, 52, routerAll)), juce::String ("123"));
        expectEquals (routerWhere (routerOne (r, 1, 60, { true, false, true })), juce::String ("13"));
        expectEquals (routerWhere (routerOne (r, 1, 60, { false, true, false })), juce::String ("2"));
        expectEquals (routerWhere (routerOne (r, 1, 60, routerNone)), juce::String());
        expect (routerEvents (routerOne (r, 1, 60, routerAll).synth (2)) == std::vector<RouterEvent> { { 10, 1, 60, 100, true } });
    }

    void testSynthChannels()
    {
        beginTest ("channels 2, 3, 4: every note goes to synth 1, 2, 3");
        MidiRouter r;
        r.prepare();

        for (int ch = 2; ch <= 4; ++ch)
            for (const auto note : { 36, 51, 60, 0, 127 })
                for (const auto& active : { routerAll, routerNone })
                    expectEquals (routerWhere (routerOne (r, ch, note, active)), juce::String (ch - 1),
                                  "channel " + juce::String (ch) + " note " + juce::String (note));
    }

    void testChannelTen()
    {
        beginTest ("channel 10: notes 36-51 go to the pads; other notes are ignored");
        MidiRouter r;
        r.prepare();
        expectEquals (routerWhere (routerOne (r, 10, 36, routerAll)), juce::String ("P"));
        expectEquals (routerWhere (routerOne (r, 10, 51, routerAll)), juce::String ("P"));
        expectEquals (routerWhere (routerOne (r, 10, 60, routerAll)), juce::String());
        expectEquals (routerWhere (routerOne (r, 10, 35, routerAll)), juce::String());
    }

    void testOtherChannels()
    {
        beginTest ("other channels: notes 36-51 go to the pads; other notes to every active synth");
        MidiRouter r;
        r.prepare();

        for (const auto ch : { 5, 9, 11, 16 })
        {
            expectEquals (routerWhere (routerOne (r, ch, 40, routerAll)), juce::String ("P"));
            expectEquals (routerWhere (routerOne (r, ch, 70, { false, false, true })), juce::String ("3"));
        }
    }

    void testOffsets()
    {
        beginTest ("events keep their sample offset; only [start, start + length) is routed, shifted to 0");
        MidiRouter r;
        r.prepare();
        juce::MidiBuffer in;
        in.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 90), 255);
        in.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 91), 256);
        in.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 92), 300);
        in.addEvent (juce::MidiMessage::noteOn (1, 39, (juce::uint8) 93), 512);
        r.route (in, 256, 256, routerAll);
        expect (routerEvents (r.pads()) == std::vector<RouterEvent> { { 0, 1, 37, 91, true }, { 44, 1, 38, 92, true } });
    }

    void testNoteOffReachesEverySynth()
    {
        beginTest ("a channel-1 note-off reaches every synth, active or not (none is left hanging)");
        MidiRouter r;
        r.prepare();
        juce::MidiBuffer in;
        in.addEvent (juce::MidiMessage::noteOff (1, 60, (juce::uint8) 0), 7);
        in.addEvent (juce::MidiMessage::noteOn (1, 61, (juce::uint8) 0), 8);   // velocity 0 = note-off
        r.route (in, 0, 512, { true, false, false });
        expectEquals (routerWhere (r), juce::String ("123"));
        expectEquals ((int) routerEvents (r.synth (1)).size(), 2);
    }

    void testVelocityZeroReleases()
    {
        beginTest ("a velocity-0 note-on releases the note (200 ms default release)");
        RouterSynthRig held, released;
        held.run (routerNoteOn (60), 4);
        released.run (routerNoteOn (60), 4);
        expectEquals (released.synth->numActive(), 1);

        juce::MidiBuffer zero;
        zero.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 0), 0);
        held.run ({}, 30);           // 0.32 s more, still held
        released.run (zero, 30);     // 0.32 s after the release starts
        expectEquals (held.synth->numActive(), 1);
        expectEquals (released.synth->numActive(), 0);
    }

    void testOrphanNoteOffIgnored()
    {
        beginTest ("an orphan note-off is ignored: the held note plays on, sample for sample");
        RouterSynthRig reference, orphan;
        reference.run (routerNoteOn (60), 2);
        orphan.run (routerNoteOn (60), 2);

        juce::MidiBuffer off;
        off.addEvent (juce::MidiMessage::noteOff (1, 61, (juce::uint8) 0), 100);
        std::vector<float> a, b;
        reference.run ({}, 8, &a);
        orphan.run (off, 8, &b);
        expect (a == b, "output unchanged");
        expectEquals (orphan.synth->numActive(), 1);
        expect (std::any_of (b.begin(), b.end(), [] (float v) { return std::abs (v) > 0.01f; }), "the held note sounds");
    }
};

static MidiRouterTests midiRouterTests;
