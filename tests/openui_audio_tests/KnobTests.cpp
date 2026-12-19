#include <openui_audio/openui_audio.h>

#include "FormTestHarness.h"
#include "StubProcessor.h"

using namespace openui;
using namespace openui::formtest;
using openui::audiotest::HostLog;

namespace
{
    /** A processor with Sixteen's swing parameter (seq_swing, 50 to 75 %), whatever else a host would have. */
    struct SwingProcessor final : juce::AudioProcessor
    {
        SwingProcessor()
        {
            addParameter (swing = new juce::AudioParameterFloat (juce::ParameterID { "seq_swing", 1 }, "Swing",
                                                                 juce::NormalisableRange<float> (50.0f, 75.0f), 50.0f,
                                                                 juce::AudioParameterFloatAttributes().withLabel ("%")));   // continuous, as Sixteen's is

            juce::NormalisableRange<float> cutoffRange (20.0f, 20000.0f);
            cutoffRange.setSkewForCentre (1000.0f);
            addParameter (cutoff = new juce::AudioParameterFloat (juce::ParameterID { "pad1_cutoff", 1 }, "Pad 1 Cutoff", cutoffRange, 20000.0f,
                                                                  juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        }

        const juce::String getName() const override                    { return "Swing"; }
        void prepareToPlay (double, int) override                      {}
        void releaseResources() override                               {}
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
        double getTailLengthSeconds() const override                   { return 0.0; }
        bool acceptsMidi() const override                              { return false; }
        bool producesMidi() const override                             { return false; }
        juce::AudioProcessorEditor* createEditor() override            { return nullptr; }
        bool hasEditor() const override                                { return false; }
        int getNumPrograms() override                                  { return 1; }
        int getCurrentProgram() override                               { return 0; }
        void setCurrentProgram (int) override                          {}
        const juce::String getProgramName (int) override               { return {}; }
        void changeProgramName (int, const juce::String&) override     {}
        void getStateInformation (juce::MemoryBlock&) override         {}
        void setStateInformation (const void*, int) override           {}

        juce::AudioParameterFloat* swing = nullptr;
        juce::AudioParameterFloat* cutoff = nullptr;
    };

    render::ComponentRegistry knobRegistry (audio::KnobServices& services)
    {
        render::ComponentRegistry r;
        render::registerStandardComponents (r);
        audio::registerKnob (r, services);
        return r;
    }

    /** Destroyed in reverse: the bridge first (it unsets the Panel's bindings), then the Panel, then the processor. */
    struct KnobRig
    {
        KnobRig()
        {
            processor.addListener (&log);
            panel.setSize (420, 640);
        }

        ~KnobRig()  { processor.removeListener (&log); }

        void load (const juce::String& program)
        {
            panel.push (program);
            panel.end();
            panel.flushForTesting();
            fmPump();
        }

        juce::Slider* dial (const juce::String& statement)  { return fmFind<juce::Slider> (panel.reconciler().find (statement)); }

        SwingProcessor processor;
        HostLog log;
        audio::KnobServices knobServices;   // empty unless a test asks: a plain host
        render::ComponentRegistry registry = knobRegistry (knobServices);
        FmTools tools;
        render::Panel panel { registry, {}, tools };
        audio::ParameterBridge bridge { processor, panel };
    };
}

struct KnobTests : juce::UnitTest
{
    KnobTests() : juce::UnitTest ("Knob", "audio") {}

    /** The width `text` takes in the knob's readout face. */
    static float readoutWidth (const juce::Component& knob, const juce::String& text)
    {
        const auto& role = theme::themeOf (knob).type.value;
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), role.size, juce::Font::plain)), text, 0.0f, 0.0f);
        return glyphs.getBoundingBox (0, -1, true).getWidth();
    }

    void runTest() override
    {
        beginTest ("a Knob bound to seq_swing shows the parameter's text, not a raw float");
        {
            KnobRig r;
            r.load ("root = Knob($seq_swing, \"Swing\")\n");
            auto* dial = r.dial ("root");
            expect (dial != nullptr, "the knob has a slider");

            if (dial != nullptr)
            {
                r.processor.swing->setValueNotifyingHost (r.processor.swing->convertTo0to1 (66.5332f));
                fmWaitFor ([&] { return std::abs (dial->getValue() - 66.5332) < 0.01; }, 3000);

                const auto text = dial->getTextFromValue (dial->getValue());
                expectEquals (text, juce::String ("67%"), "swing reads as a whole percent, with its unit");
                expect (! text.contains ("5332"), "not the raw float");

                auto* knob = r.panel.reconciler().find ("root");
                expect (knob != nullptr && knob->getPreferredWidth (0) >= (int) std::ceil (readoutWidth (*knob, "75%")), "room for the longest swing text, 75%");
                expect (knob != nullptr && knob->getPreferredWidth (0) >= (int) std::ceil (readoutWidth (*knob, "50%")), "and 50%");
            }
        }

        beginTest ("a Knob bound to a pad cutoff at maximum shows the full text, with no ellipsis");
        {
            KnobRig r;
            r.load ("root = Knob($pad1_cutoff, \"Cutoff 1\")\n");   // the parameter's default is its maximum, 20000 Hz
            auto* dial = r.dial ("root");
            auto* knob = r.panel.reconciler().find ("root");
            expect (dial != nullptr && knob != nullptr, "the knob exists");

            if (dial != nullptr && knob != nullptr)
            {
                const auto text = dial->getTextFromValue (dial->getValue());
                expectEquals (text, juce::String ("20 kHz"));
                expect (! text.contains ("..."), "no ellipsis in the text");
                expect (knob->getPreferredWidth (0) >= (int) std::ceil (readoutWidth (*knob, text)), "the readout fits its own text");

                for (const auto* longest : { "20 kHz", "20 Hz", "19.9 kHz", "999 Hz" })
                    expect (knob->getPreferredWidth (0) >= (int) std::ceil (readoutWidth (*knob, longest)),
                            juce::String ("the readout has room for ") + longest);

                r.processor.cutoff->setValueNotifyingHost (r.processor.cutoff->convertTo0to1 (4200.0f));
                fmWaitFor ([&] { return std::abs (dial->getValue() - 4200.0) < 5.0; }, 3000);
                expectEquals (dial->getTextFromValue (dial->getValue()), juce::String ("4.2 kHz"));
            }
        }

        beginTest ("a small Knob bound to a pad cutoff has a 40 px dial and still shows \"20 kHz\" in full");
        {
            KnobRig r;
            r.load ("root = Knob($pad1_cutoff, \"Pad 1\", 0, 1, \"small\")\n");
            auto* dial = r.dial ("root");
            auto* knob = r.panel.reconciler().find ("root");
            expect (dial != nullptr && knob != nullptr, "the knob exists");

            if (dial != nullptr && knob != nullptr)
            {
                expectEquals (dial->getWidth(), 40);
                expectEquals (dial->getHeight(), 40);
                const auto text = dial->getTextFromValue (dial->getValue());
                expectEquals (text, juce::String ("20 kHz"));
                expect (! text.contains ("..."), "no ellipsis");
                expect (knob->getPreferredWidth (0) >= (int) std::ceil (readoutWidth (*knob, text)), "room for the readout");
                expect (knob->getPreferredWidth (0) < 64, "narrower than the full knob");
                expect (dial->getX() == (knob->getWidth() - 40) / 2, "the dial is centred in the knob's column");
            }
        }

        beginTest ("a cutoff just under 1 kHz reads in kHz, not as 1000 Hz");
        {
            KnobRig r;
            r.load ("root = Knob($pad1_cutoff, \"Cutoff 1\")\n");
            auto* dial = r.dial ("root");
            expect (dial != nullptr, "the knob has a slider");

            if (dial != nullptr)
            {
                for (const auto& [hz, shown] : { std::pair { 999.9, "1 kHz" }, std::pair { 999.4, "999 Hz" }, std::pair { 1000.0, "1 kHz" },
                                                 std::pair { 1049.0, "1 kHz" }, std::pair { 19999.9, "20 kHz" } })
                    expectEquals (dial->getTextFromValue (hz), juce::String (shown), juce::String (hz) + " Hz");
            }
        }

        beginTest ("the focus ring is as wide as the theme's focusWidth");
        {
            KnobRig r;
            r.panel.setTheme (theme::Theme::highContrast);
            r.load ("root = Knob($seq_swing, \"Swing\")\n");
            auto* dial = r.dial ("root");
            expect (dial != nullptr, "the knob has a slider");

            if (dial != nullptr)
            {
                dial->setBounds (0, 0, 60, 60);
                dial->getProperties().set ("focusRingForTest", true);   // a headless test cannot take the focus
                const auto image = dial->createComponentSnapshot (dial->getLocalBounds(), false);
                const auto& t = theme::themeOf (*dial);
                expectWithinAbsoluteError (t.focusWidth, 2.0f, 1.0e-6f, "high contrast is 2 px");
                // The ring's left edge at the dial's middle: pixels 0 and 1 are inside a 2 px stroke (a 1 px one leaves pixel 1 bare).
                expect (image.getPixelAt (0, 30).getAlpha() > 200, "the outer pixel of the ring");
                expect (image.getPixelAt (1, 30).getAlpha() > 200, "and the second: two pixels wide");
            }
        }

        beginTest ("knob bound to seq_swing writes the parameter with a gesture");
        {
            KnobRig r;
            r.load ("root = Knob($seq_swing, \"Swing\")\n");
            auto* dial = r.dial ("root");
            expect (dial != nullptr, "the knob has a rotary slider");

            if (dial != nullptr)
            {
                expect (dial->isRotary(), "a rotary slider");
                expectWithinAbsoluteError (dial->getMinimum(), 50.0, 1.0e-6, "range from the parameter");
                expectWithinAbsoluteError (dial->getMaximum(), 75.0, 1.0e-6);

                r.log.clear();
                dial->onDragStart();
                dial->setValue (62.0, juce::sendNotificationSync);
                dial->setValue (66.4, juce::sendNotificationSync);
                dial->onDragEnd();
                fmPump();

                expectEquals (r.log.begins.load(), 1, "one gesture");
                expectEquals (r.log.ends.load(), 1);
                expect (r.log.changes.load() >= 1, "the parameter moved");
                expectWithinAbsoluteError (r.processor.swing->get(), 66.4f, 0.1f, "the swing is the dragged value");
                expectWithinAbsoluteError ((double) r.panel.runtime().store().get ("$seq_swing"), 66.4, 0.1, "and the variable follows");

                // The host moves it (automation): the knob shows it.
                r.processor.swing->setValueNotifyingHost (r.processor.swing->convertTo0to1 (55.0f));
                fmWaitFor ([&] { return std::abs (dial->getValue() - 55.0) < 0.2; }, 3000);
                expectWithinAbsoluteError (dial->getValue(), 55.0, 0.2, "the knob shows the host's value");

                // A key step is one complete gesture, not a drag.
                r.log.clear();
                expect (dial->keyPressed (juce::KeyPress (juce::KeyPress::upKey)), "the knob takes arrow keys");
                fmPump();
                expectEquals (r.log.begins.load(), 1, "a key step is one gesture");
                expectEquals (r.log.ends.load(), 1);
                expect (r.processor.swing->get() > 55.0f, "and it moved the parameter");

                // It paints (the dial, the name and the value) without a window.
                if (auto* knob = r.panel.reconciler().find ("root"))
                    expect (knob->createComponentSnapshot (knob->getLocalBounds()).isValid(), "paints");
            }
        }

        beginTest ("knob ignores the model's range for a bound name");
        {
            KnobRig r;
            r.load ("root = Stack([bound, free])\n"
                    "bound = Knob($seq_swing, \"Swing\", 0, 5)\n"
                    "free = Knob($amount, \"Amount\", 10, 20)\n");
            auto* bound = r.dial ("bound");
            auto* free = r.dial ("free");
            expect (bound != nullptr && free != nullptr, "both knobs exist");

            if (bound != nullptr && free != nullptr)
            {
                expectWithinAbsoluteError (bound->getMinimum(), 50.0, 1.0e-6, "a bound name keeps the parameter's range");
                expectWithinAbsoluteError (bound->getMaximum(), 75.0, 1.0e-6);
                expectWithinAbsoluteError (free->getMinimum(), 10.0, 1.0e-6, "a name nobody owns takes the program's");
                expectWithinAbsoluteError (free->getMaximum(), 20.0, 1.0e-6);

                free->setValue (15.0, juce::sendNotificationSync);   // an unbound knob writes its own variable
                r.panel.flushForTesting();
                expectWithinAbsoluteError ((double) r.panel.runtime().store().get ("$amount"), 15.0, 1.0e-6);
            }
        }

        beginTest ("knob on an unused param is dimmed with a reason");
        {
            KnobRig r;
            juce::String reason = "A compressor uses five settings; this one does nothing.";
            juce::StringArray asked;
            r.knobServices.unusedReason = [&] (const juce::String& id) { asked.addIfNotAlreadyThere (id); return id == "pad1_cutoff" ? reason : juce::String(); };
            r.load ("root = Stack([idle, busy])\nidle = Knob($pad1_cutoff, \"Cutoff\")\nbusy = Knob($seq_swing, \"Swing\")\n");
            auto* idle = r.dial ("idle");
            auto* busy = r.dial ("busy");
            expect (idle != nullptr && busy != nullptr, "both knobs exist");

            if (idle != nullptr && busy != nullptr)
            {
                expect (asked.contains ("pad1_cutoff"), "the host is asked by parameter ID: " + asked.joinIntoString (", "));
                expectEquals (idle->getTooltip(), reason, "the reason is the knob's tooltip");
                expectLessThan (idle->getAlpha(), 1.0f, "drawn dimmed");
                expectEquals (busy->getTooltip(), juce::String(), "a used setting has no such tooltip");
                expectEquals (busy->getAlpha(), 1.0f, "and is drawn as usual");

                reason = {};   // the slot's type changed: the setting is used again
                expect (fmWaitFor ([idle] { return juce::exactlyEqual (idle->getAlpha(), 1.0f); }, 2000), "updates when the type changes");
                expectEquals (idle->getTooltip(), juce::String());
            }
        }
    }
};

static KnobTests knobTests;
