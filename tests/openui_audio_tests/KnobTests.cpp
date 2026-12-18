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
                                                                 juce::NormalisableRange<float> (50.0f, 75.0f, 0.1f), 50.0f,
                                                                 juce::AudioParameterFloatAttributes().withLabel ("%")));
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

    void runTest() override
    {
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
