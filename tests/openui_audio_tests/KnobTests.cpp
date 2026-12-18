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

    render::ComponentRegistry knobRegistry()
    {
        render::ComponentRegistry r;
        render::registerStandardComponents (r);
        audio::registerKnob (r);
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
        render::ComponentRegistry registry = knobRegistry();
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
    }
};

static KnobTests knobTests;
