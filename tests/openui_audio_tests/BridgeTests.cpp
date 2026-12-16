#include <openui_audio/openui_audio.h>

#include "FormTestHarness.h"
#include "StubProcessor.h"

#include <cmath>
#include <functional>
#include <thread>

#if defined (__has_cpp_attribute)
 #if __has_cpp_attribute (clang::nonblocking)
  #define OPENUI_TEST_NONBLOCKING [[clang::nonblocking]]
 #endif
#endif

#ifndef OPENUI_TEST_NONBLOCKING
 #define OPENUI_TEST_NONBLOCKING
#endif

using namespace openui::formtest;
using openui::audio::ParameterBridge;
using openui::audiotest::HostLog;
using openui::audiotest::StubProcessor;

namespace
{
    /** Destroyed in reverse: the bridge first (it unsets the Panel's bindings), then the Panel, then the processor. */
    struct Rig
    {
        Rig()   { processor.addListener (&log); }
        ~Rig()  { processor.removeListener (&log); }

        juce::var state (const juce::String& name)  { return h.state (name); }

        void click (const juce::String& statement)
        {
            if (auto* b = fmFind<juce::Button> (h.at (statement)))
                b->triggerClick();

            fmPump();
            h.panel.flushForTesting();
        }

        StubProcessor processor;
        HostLog log;
        FmHarness h;
        ParameterBridge bridge { processor, h.panel };
    };

    const char* const sliderProgram =
        "root = Slider(\"c\", \"continuous\", 20, 20000, 1, [1000], \"Cutoff\", {}, $cutoff)\n";

    /** What a host's audio thread does with automation: the VST3 wrapper's processParameterChanges ends in
        setValueNotifyingHost. Built with -fsanitize=realtime this is a realtime region, so whatever a parameter's
        listeners do that blocks or allocates is reported; tests/rt/rtsan_bridge_gate.py reads the reports. */
    void automateOnAudioThread (juce::RangedAudioParameter& p, int steps) noexcept OPENUI_TEST_NONBLOCKING
    {
        for (int i = 1; i <= steps; ++i)
            p.setValueNotifyingHost ((float) i / (float) steps);
    }

    void allButtons (juce::Component* c, std::vector<juce::Button*>& out)
    {
        if (c == nullptr)
            return;

        if (auto* b = dynamic_cast<juce::Button*> (c))
            out.push_back (b);

        for (auto* child : c->getChildren())
            allButtons (child, out);
    }

    /** Counts the Runtime's evaluations (onChange) while alive, keeping the Panel's own onChange working. */
    struct ChangeCounter
    {
        explicit ChangeCounter (openui::lang::Runtime& r) : rt (r), previous (r.onChange)
        {
            rt.onChange = [this] { ++count; if (previous) previous(); };
        }

        ~ChangeCounter()  { rt.onChange = previous; }

        openui::lang::Runtime& rt;
        std::function<void()> previous;
        int count = 0;
    };

    /** Types as a person does, one key at a time, each key's change message and the Panel's pass run before the next
        (fmType inserts a whole string as one change, which hides what each keystroke's write does). Replaces the text. */
    void typeKeys (FmHarness& h, juce::TextEditor& field, const juce::String& text, std::function<void (const juce::String&)> afterKey = {})
    {
        field.selectAll();

        for (int i = 0; i < text.length(); ++i)
        {
            fmType (h, field, text.substring (i, i + 1));

            if (afterKey)
                afterKey (text.substring (0, i + 1));
        }
    }

    /** The person leaves the field. No window: JUCE's own focusLost, then its posted blur. */
    void blur (FmHarness& h, juce::TextEditor& field)
    {
        static_cast<juce::Component&> (field).focusLost (juce::Component::focusChangedByMouseClick);
        fmPump();
        h.panel.flushForTesting();
    }

    juce::String diagnosticsText (const std::vector<openui::lang::Diagnostic>& ds)
    {
        juce::StringArray out;

        for (const auto& d : ds)
            out.add (d.code + ": " + d.message);

        return out.joinIntoString (" | ");
    }
}

struct BridgeTests : juce::UnitTest
{
    BridgeTests() : juce::UnitTest ("Parameter bridge", "audio") {}

    void runTest() override
    {
        beginTest ("both ways, every stub parameter");
        {
            Rig r;
            r.h.load ("root = Stack([c, o, m, w])\n"
                      "c = Button(\"C\", @Set($cutoff, 1200))\n"
                      "o = Button(\"O\", @Set($octave, 1))\n"
                      "m = Button(\"M\", @Set($mute, true))\n"
                      "w = Button(\"W\", @Set($wave, \"Square\"))\n");

            r.click ("c");
            expectWithinAbsoluteError (r.processor.cutoff->get(), 1200.0f, 0.1f, "cutoff from @Set");
            r.click ("o");
            expectEquals (r.processor.octave->get(), 1, "octave from @Set");
            r.click ("m");
            expect (r.processor.mute->get(), "mute from @Set");
            r.click ("w");
            expectEquals (r.processor.wave->getIndex(), 1, "wave from @Set");

            auto& p = r.processor;
            p.cutoff->setValueNotifyingHost (p.cutoff->convertTo0to1 (3000.0f));
            p.octave->setValueNotifyingHost (p.octave->convertTo0to1 (-2.0f));
            p.mute->setValueNotifyingHost (0.0f);
            p.wave->setValueNotifyingHost (p.wave->convertTo0to1 (0.0f));
            fmPump();

            expectWithinAbsoluteError ((double) r.state ("$cutoff"), (double) p.cutoff->get(), 1.0e-6, "cutoff to the store");
            expectWithinAbsoluteError ((double) r.state ("$cutoff"), 3000.0, 0.1);
            expect (r.state ("$octave").isInt(), "an int parameter stores an integer");
            expectEquals ((int) r.state ("$octave"), -2);
            expect (r.state ("$mute").isBool(), "a bool parameter stores a bool");
            expect (! (bool) r.state ("$mute"));
            expectEquals (r.state ("$wave").toString(), juce::String ("Saw"), "a choice stores its text");
        }

        beginTest ("choice text is matched and normalised");
        {
            Rig r;
            r.h.load ("root = Button(\"W\", @Set($wave, \"saw\"))\n");
            r.click ("root");
            expectEquals (r.processor.wave->getIndex(), 0);
            expectEquals (r.state ("$wave").toString(), juce::String ("Saw"));
        }

        beginTest ("wrong-kind writes are ignored");
        {
            Rig r;
            r.h.load ("root = Stack([c, w])\n"
                      "c = Button(\"C\", @Set($cutoff, \"loud\"))\n"
                      "w = Button(\"W\", @Set($wave, \"triangle\"))\n");
            r.log.clear();

            r.click ("c");
            expectEquals (r.processor.cutoff->get(), 1000.0f, "cutoff unchanged");
            expectWithinAbsoluteError ((double) r.state ("$cutoff"), 1000.0, 1.0e-6, "the store shows the parameter again");
            const auto& afterCutoff = r.h.panel.runtime().actionErrors();
            expectEquals ((int) afterCutoff.size(), 1, diagnosticsText (afterCutoff));

            if (afterCutoff.size() == 1)
            {
                expectEquals (afterCutoff[0].code, juce::String ("runtime-error"));
                expectEquals (afterCutoff[0].message, juce::String ("$cutoff takes a number, not \"loud\""));
            }

            r.click ("w");
            expectEquals (r.processor.wave->getIndex(), 2, "wave unchanged");
            expectEquals (r.state ("$wave").toString(), juce::String ("Sine"));
            const auto& afterWave = r.h.panel.runtime().actionErrors();
            expectEquals ((int) afterWave.size(), 1, diagnosticsText (afterWave));

            if (afterWave.size() == 1)
            {
                expectEquals (afterWave[0].code, juce::String ("runtime-error"));
                expectEquals (afterWave[0].message, juce::String ("$wave takes one of Saw, Square, Sine, not \"triangle\""));
            }

            expectEquals (r.log.changes.load(), 0, "no parameter moved");
            expectEquals (r.log.begins.load(), 0);
        }

        beginTest ("reset goes to the parameter default");
        {
            Rig r;
            r.h.load ("root = Stack([s, z])\n"
                      "s = Button(\"S\", @Set($cutoff, 5000))\n"
                      "z = Button(\"Z\", @Reset($cutoff))\n");
            r.click ("s");
            expectWithinAbsoluteError (r.processor.cutoff->get(), 5000.0f, 0.1f);
            r.log.clear();

            r.click ("z");
            const juce::RangedAudioParameter& cutoffParam = *r.processor.cutoff;   // getDefaultValue is private in AudioParameterFloat
            const auto def = cutoffParam.convertFrom0to1 (cutoffParam.getDefaultValue());
            expectWithinAbsoluteError (r.processor.cutoff->get(), def, 1.0e-3f);
            expectWithinAbsoluteError (r.processor.cutoff->get(), 1000.0f, 0.1f);
            expectEquals (r.log.begins.load(), 1, "one complete gesture");
            expectEquals (r.log.ends.load(), 1);
            expectWithinAbsoluteError ((double) r.state ("$cutoff"), (double) def, 1.0e-3, "the store mirrors it");
        }

        beginTest ("declared default does not move the sound");
        {
            Rig r;
            r.log.clear();
            r.h.load (juce::String ("$cutoff = 500\n") + sliderProgram);
            fmPump();
            expectEquals (r.processor.cutoff->get(), 1000.0f);
            expectWithinAbsoluteError ((double) r.state ("$cutoff"), 1000.0, 1.0e-6);
            expectEquals (r.log.changes.load(), 0);
            expectEquals (r.log.begins.load(), 0);

            if (auto* slider = fmFind<juce::Slider> (r.h.at ("root")))
                expectWithinAbsoluteError (slider->getValue(), 1000.0, 0.1, "the control shows the parameter");
            else
                expect (false, "no slider");
        }

        beginTest ("bound slider drag is one gesture");
        {
            Rig r;
            r.h.load (sliderProgram);
            auto* slider = fmFind<juce::Slider> (r.h.at ("root"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                r.log.clear();
                slider->onDragStart();
                slider->setValue (2000.0, juce::sendNotificationSync);
                slider->setValue (3000.0, juce::sendNotificationSync);
                slider->onDragEnd();
                fmPump();

                expectEquals (r.log.begins.load(), 1);
                expectEquals (r.log.ends.load(), 1);
                expect (r.log.changes.load() >= 1);
                expectWithinAbsoluteError (r.processor.cutoff->get(), 3000.0f, 0.1f);
                expectWithinAbsoluteError ((double) r.state ("$cutoff"), 3000.0, 0.1);
            }
        }

        beginTest ("two controls, one parameter");
        {
            Rig r;
            r.h.load ("root = Stack([a, b])\n"
                      "a = Slider(\"a\", \"continuous\", 20, 20000, 1, [1000], \"A\", {}, $cutoff)\n"
                      "b = Slider(\"b\", \"continuous\", 20, 20000, 1, [1000], \"B\", {}, $cutoff)\n");
            auto* first = fmFind<juce::Slider> (r.h.at ("a"));
            auto* second = fmFind<juce::Slider> (r.h.at ("b"));
            expect (first != nullptr && second != nullptr && first != second);

            if (first != nullptr && second != nullptr)
            {
                r.log.clear();
                first->onDragStart();

                for (auto v : { 2000.0, 3000.0, 4000.0 })
                {
                    first->setValue (v, juce::sendNotificationSync);
                    expectWithinAbsoluteError (second->getValue(), v, 0.1, "the second shows each new value");
                }

                first->onDragEnd();
                fmPump();
                r.h.panel.flushForTesting();
                expectEquals (r.log.begins.load(), 1, "exactly one begin");
                expectEquals (r.log.ends.load(), 1, "exactly one end");
                expectWithinAbsoluteError (second->getValue(), 4000.0, 0.1);
            }
        }

        beginTest ("host automation from the audio thread is not echoed (final review C1)");
        {
            Rig r;
            r.h.load ("$modes = {}\n"
                      "root = Stack([c, m])\n"
                      "c = Slider(\"c\", \"continuous\", 20, 20000, 1, [1000], \"Cutoff\", {}, $cutoff)\n"
                      "m = SwitchGroup(\"modes\", [SwitchItem(\"Mute\", \"\", \"mute\")], \"clear\", $modes)\n");
            r.log.clear();

            std::atomic<bool> done { false };
            std::thread audio ([&]
            {
                automateOnAudioThread (*r.processor.cutoff, 1000);
                automateOnAudioThread (*r.processor.mute, 1);
                done = true;
            });

            fmWaitFor ([&] { return done.load(); }, 30000);
            audio.join();

            auto* slider = fmFind<juce::Slider> (r.h.at ("c"));
            expect (slider != nullptr);
            const auto followed = fmWaitFor ([&]
            {
                r.h.panel.flushForTesting();
                return std::abs ((double) r.state ("$cutoff") - 20000.0) < 1.0e-3 && r.state ("$mute").isBool()
                         && (bool) r.state ("$mute") && slider != nullptr && std::abs (slider->getValue() - 20000.0) < 0.1;
            }, 30000);

            expect (followed, "the store and the control follow on the message thread");
            expectEquals (r.log.begins.load(), 0, "no gesture");
            expectEquals (r.log.ends.load(), 0);
            expectEquals (r.log.changes.load(), 1001, "only the host's own changes");
        }

        beginTest ("a host batch evaluates once (final review I1)");
        {
            Rig r;
            r.h.load (sliderProgram);
            auto& p = r.processor;
            auto storeFollows = [&]
            {
                return std::abs ((double) r.state ("$cutoff") - 3000.0) < 0.1 && (int) r.state ("$octave") == 1
                         && (bool) r.state ("$mute") && r.state ("$wave").toString() == "Square";
            };

            {
                ChangeCounter counted (r.h.panel.runtime());
                p.cutoff->setValueNotifyingHost (p.cutoff->convertTo0to1 (3000.0f));   // a preset recall, on the message thread
                p.octave->setValueNotifyingHost (p.octave->convertTo0to1 (1.0f));
                p.mute->setValueNotifyingHost (1.0f);
                p.wave->setValueNotifyingHost (p.wave->convertTo0to1 (1.0f));
                expect (fmWaitFor (storeFollows), "the store follows the recall");
                expectEquals (counted.count, 1, "four parameters from the message thread, one evaluation");
            }

            std::thread audio ([&]
            {
                automateOnAudioThread (*p.cutoff, 1);   // every parameter to its end
                automateOnAudioThread (*p.octave, 1);
                automateOnAudioThread (*p.wave, 1);
            });
            audio.join();

            ChangeCounter counted (r.h.panel.runtime());
            expect (fmWaitFor ([&] { return std::abs ((double) r.state ("$cutoff") - 20000.0) < 0.1 && (int) r.state ("$octave") == 2
                                              && r.state ("$wave").toString() == "Sine"; }),
                    "the store follows the audio thread");
            expectEquals (counted.count, 1, "three parameters from the audio thread, one evaluation");
        }

        beginTest ("read-only publish");
        {
            Rig r;
            r.bridge.addReadOnly ({ "meter_peak_l" });
            r.bridge.publish ("meter_peak_l", -6.0);
            expectEquals ((double) r.state ("$meter_peak_l"), -6.0);

            r.h.load ("root = Button(\"Z\", @Set($meter_peak_l, 0))\n");
            r.click ("root");
            expectEquals ((double) r.state ("$meter_peak_l"), 0.0, "the program's write stands until the next publish");

            r.bridge.publish ("meter_peak_l", -6.0);
            expectEquals ((double) r.state ("$meter_peak_l"), -6.0, "the next publish restores it");

            auto& rt = r.h.panel.runtime();
            int changes = 0;
            auto previous = rt.onChange;
            rt.onChange = [&] { ++changes; if (previous) previous(); };

            r.bridge.publish ("meter_peak_l", -6.0);
            expectEquals (changes, 0, "an unchanged value marks nothing dirty");
            r.bridge.publish ("meter_peak_l", -3.0);
            expectEquals (changes, 1, "a changed value does");
            rt.onChange = previous;

            r.bridge.addReadOnly ({ "meter_peak_r", "true_peak" });
            ChangeCounter counted (rt);
            r.bridge.publish ({ { "meter_peak_l", -1.0 }, { "meter_peak_r", -2.0 }, { "true_peak", -0.5 } });
            expectEquals (counted.count, 1, "a batch of three changed values: one evaluation (final review I1)");
            expectEquals ((double) r.state ("$meter_peak_r"), -2.0);
            expectEquals ((double) r.state ("$true_peak"), -0.5);
            r.bridge.publish ({ { "meter_peak_l", -1.0 }, { "meter_peak_r", -2.0 } });
            expectEquals (counted.count, 1, "an unchanged batch: none");
        }

        beginTest ("bound names, kinds and current values");
        {
            Rig r;
            expectEquals (r.bridge.boundNames().joinIntoString (","), juce::String ("$cutoff,$mix,$mute,$octave,$wave"),
                          "gain-db is not a legal variable name");

            const auto cutoff = r.bridge.describe ("$cutoff");
            expect (cutoff.has_value() && cutoff->kind == openui::render::BoundValue::Kind::number);

            if (cutoff)
            {
                expectEquals (cutoff->range.start, 20.0);
                expectEquals (cutoff->range.end, 20000.0);
                expectWithinAbsoluteError (cutoff->range.interval, 0.1, 1.0e-6);
                expectWithinAbsoluteError (cutoff->range.convertFrom0to1 (0.5), 1000.0, 0.5, "the skew is the parameter's");
                expectWithinAbsoluteError ((double) cutoff->defaultValue, 1000.0, 1.0e-6);
                expect (cutoff->toText != nullptr);

                const juce::RangedAudioParameter& cutoffParam = *r.processor.cutoff;   // getText is private in AudioParameterFloat

                if (cutoff->toText)
                    expectEquals (cutoff->toText (1200.0), cutoffParam.getText (cutoffParam.convertTo0to1 (1200.0f), 0));
            }

            const auto octave = r.bridge.describe ("octave");   // a bare name, as a toggle item passes it
            expect (octave.has_value() && octave->kind == openui::render::BoundValue::Kind::number);

            if (octave)
            {
                expectEquals (octave->range.interval, 1.0, "an int parameter has interval 1");
                expect (octave->defaultValue.isInt());
            }

            const auto mute = r.bridge.describe ("mute");
            expect (mute.has_value() && mute->kind == openui::render::BoundValue::Kind::toggle);

            if (mute)
                expect (mute->defaultValue.isBool() && ! (bool) mute->defaultValue);

            const auto wave = r.bridge.describe ("$wave");
            expect (wave.has_value() && wave->kind == openui::render::BoundValue::Kind::choice);

            if (wave)
            {
                expectEquals (wave->choices.joinIntoString (","), juce::String ("Saw,Square,Sine"));
                expectEquals (wave->defaultValue.toString(), juce::String ("Sine"));
            }

            expect (! r.bridge.describe ("$gain-db").has_value());
            expect (! r.bridge.describe ("$nothing").has_value());
            expect (r.bridge.connect ("$nothing", nullptr) == nullptr);

            r.processor.octave->setValueNotifyingHost (r.processor.octave->convertTo0to1 (2.0f));
            auto waveLink = r.bridge.connect ("$wave", [] (const juce::var&) {});
            auto muteLink = r.bridge.connect ("mute", [] (const juce::var&) {});
            auto octaveLink = r.bridge.connect ("$octave", [] (const juce::var&) {});
            expect (waveLink != nullptr && muteLink != nullptr && octaveLink != nullptr, "connect never refuses a described name");

            if (waveLink != nullptr && muteLink != nullptr && octaveLink != nullptr)
            {
                expectEquals (waveLink->current().toString(), juce::String ("Sine"));
                expect (muteLink->current().isBool() && ! (bool) muteLink->current());
                expect (octaveLink->current().isInt());
                expectEquals ((int) octaveLink->current(), 2);
            }
        }

        beginTest ("a toggle item binds by its bare name");
        {
            Rig r;
            r.processor.mute->setValueNotifyingHost (1.0f);
            r.h.load ("$modes = {}\n"
                      "root = SwitchGroup(\"modes\", [SwitchItem(\"Mute\", \"\", \"mute\")], \"clear\", $modes)\n");
            auto* toggle = fmFind<juce::Button> (r.h.at ("root"));
            expect (toggle != nullptr);

            if (toggle != nullptr)
            {
                expect (toggle->getToggleState(), "shows the parameter at load");
                r.log.clear();
                r.click ("root");
                expect (! r.processor.mute->get(), "a click moves the parameter");
                expectEquals (r.log.begins.load(), 1, "as one complete gesture");
                expectEquals (r.log.ends.load(), 1);
                expect (! (bool) r.state ("$mute"));
            }
        }

        beginTest ("a complete, then a re-parse, still shows the new value");
        {
            Rig r;
            r.h.load (sliderProgram);
            auto* slider = fmFind<juce::Slider> (r.h.at ("root"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                r.log.clear();
                expect (slider->keyPressed (juce::KeyPress (juce::KeyPress::rightKey)));
                const auto moved = r.processor.cutoff->get();
                expect (moved != 1000.0f, "the key moved the parameter");
                expectEquals (r.log.begins.load(), 1);

                r.h.patch ("root = Slider(\"c\", \"continuous\", 20, 20000, 1, [1000], \"Cut\", {}, $cutoff)\n");
                fmPump();
                auto* after = fmFind<juce::Slider> (r.h.at ("root"));
                expect (after == slider, "the control is kept");

                if (after != nullptr)
                    expectWithinAbsoluteError (after->getValue(), (double) moved, 1.0e-3, "the control shows the new value");

                expectWithinAbsoluteError ((double) r.state ("$cutoff"), (double) moved, 1.0e-3, "the store holds it");
            }
        }

        beginTest ("a control that is not binding-aware moves the parameter (final review I2)");
        {
            Rig r;
            r.h.load ("root = Stack([w, o, s])\n"
                      "w = RadioGroup(\"w\", [RadioItem(\"Saw\", \"\", \"Saw\"), RadioItem(\"Square\", \"\", \"Square\")], \"Sine\", {}, $wave)\n"
                      "o = Select(\"o\", [SelectItem(\"1\", \"One\")], \"\", {}, $octave)\n"
                      "s = Select(\"s\", [SelectItem(\"Saw\", \"Saw\"), SelectItem(\"Square\", \"Square\"), SelectItem(\"Sine\", \"Sine\")], \"\", {}, $wave)\n");

            std::vector<juce::Button*> radios;
            allButtons (r.h.at ("w"), radios);
            expectEquals ((int) radios.size(), 2);

            if (radios.size() == 2)
            {
                r.log.clear();
                radios[1]->triggerClick();   // Square
                fmPump();
                r.h.panel.flushForTesting();
                expectEquals (r.processor.wave->getIndex(), 1, "a RadioGroup pick moves the oscillator");
                expectEquals (r.log.begins.load(), 1, "as one complete gesture");
                expectEquals (r.log.ends.load(), 1);
                expectEquals (r.state ("$wave").toString(), juce::String ("Square"), "the store agrees with the sound");
            }

            auto* select = fmFind<juce::ComboBox> (r.h.at ("s"));
            expect (select != nullptr);

            if (select != nullptr)
            {
                r.log.clear();
                select->setSelectedId (1, juce::sendNotificationSync);   // Saw, through the binding-aware Select
                fmPump();
                r.h.panel.flushForTesting();
                expectEquals (r.processor.wave->getIndex(), 0);
                expectEquals (r.log.begins.load(), 1, "a binding-aware control: still exactly one gesture");
                expectEquals (r.log.ends.load(), 1);
            }

            auto* octave = fmFind<juce::ComboBox> (r.h.at ("o"));
            expect (octave != nullptr);

            if (octave != nullptr)
            {
                r.log.clear();
                octave->setSelectedId (1, juce::sendNotificationSync);   // writes the text "1": a whole number (part 0 N1)
                fmPump();
                r.h.panel.flushForTesting();
                expectEquals (r.processor.octave->get(), 1, "a Select over an int parameter moves it");
                expect (r.state ("$octave").isInt() && (int) r.state ("$octave") == 1, "the store shows the parameter's number");
                expectEquals (r.log.begins.load(), 1, "as one complete gesture");
                expectEquals (r.log.ends.load(), 1);
            }
        }

        beginTest ("an action during a drag joins the open gesture (final review m1)");
        {
            Rig r;
            r.h.load ("root = Stack([c, s])\n"
                      "c = Slider(\"c\", \"continuous\", 20, 20000, 1, [1000], \"Cutoff\", {}, $cutoff)\n"
                      "s = Button(\"S\", @Set($cutoff, 5000))\n");
            auto* slider = fmFind<juce::Slider> (r.h.at ("c"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                r.log.clear();
                slider->onDragStart();
                slider->setValue (2000.0, juce::sendNotificationSync);
                r.click ("s");
                expectWithinAbsoluteError (r.processor.cutoff->get(), 5000.0f, 0.1f, "the action moves the sound");
                expectEquals (r.log.begins.load(), 1, "no second begin inside the drag");
                expectEquals (r.log.ends.load(), 0, "the drag's gesture is still open");

                slider->onDragEnd();
                fmPump();
                expectEquals (r.log.begins.load(), 1);
                expectEquals (r.log.ends.load(), 1, "the drag ends it, once");
            }
        }

        beginTest ("a value that is not finite is the wrong kind (final review m2)");
        {
            Rig r;
            r.h.load ("root = Stack([n, i])\n"
                      "n = Button(\"N\", @Set($cutoff, 1e999 - 1e999))\n"
                      "i = Button(\"I\", @Set($cutoff, 1e999))\n");
            r.log.clear();

            for (auto* statement : { "n", "i" })
            {
                r.click (statement);
                expectEquals (r.processor.cutoff->get(), 1000.0f, juce::String (statement) + ": the parameter is unchanged");
                expect (std::isfinite ((double) r.state ("$cutoff")), "the store shows the parameter again");
                expectEquals ((int) r.h.panel.runtime().actionErrors().size(), 1, diagnosticsText (r.h.panel.runtime().actionErrors()));
            }

            expectEquals (r.log.changes.load(), 0, "nothing reached the host");
            expectEquals (r.log.begins.load(), 0);
        }

        beginTest ("numeric text reaches a number parameter (part 0 N1)");
        {
            // An Input is not binding-aware: it writes its text to the store, and the bridge reads the text as a number.
            Rig r;
            r.h.load ("root = Stack([c, o])\n"
                      "c = Input(\"c\", \"\", \"text\", {}, $cutoff)\n"
                      "o = Input(\"o\", \"\", \"text\", {}, $octave)\n");
            auto* cutoff = fmEditor (r.h.at ("c"));
            auto* octave = fmEditor (r.h.at ("o"));
            expect (cutoff != nullptr && octave != nullptr);

            const auto type = [&r] (juce::TextEditor& field, const juce::String& text)
            {
                field.selectAll();   // as a person replaces the field's text
                fmType (r.h, field, text);
            };

            const auto lastError = [&r]
            {
                const auto& errors = r.h.panel.runtime().actionErrors();
                return errors.empty() ? juce::String() : errors.back().message;
            };

            if (cutoff != nullptr && octave != nullptr)
            {
                r.log.clear();
                type (*cutoff, "1200");
                expectWithinAbsoluteError (r.processor.cutoff->get(), 1200.0f, 0.1f, "typed text moves the sound");
                expectWithinAbsoluteError ((double) r.state ("$cutoff"), 1200.0, 0.1, "the store holds the parameter's number");
                expectEquals (r.log.begins.load(), 1, "as one complete gesture");
                expectEquals (r.log.ends.load(), 1);

                for (auto* bad : { "12abc", "nan", "inf" })
                {
                    r.log.clear();
                    type (*cutoff, bad);
                    expectWithinAbsoluteError (r.processor.cutoff->get(), 1200.0f, 0.1f, juce::String (bad) + ": unchanged");
                    expectEquals (r.log.changes.load(), 0, juce::String (bad) + ": nothing reached the host");
                    expectEquals (lastError(), "$cutoff takes a number, not \"" + juce::String (bad) + "\"");
                }

                r.log.clear();
                type (*octave, "1");
                expectEquals (r.processor.octave->get(), 1, "a whole number reaches an int parameter");

                type (*octave, "3.5");
                expectEquals (r.processor.octave->get(), 1, "3.5 is not a whole number: unchanged");
                expectEquals (lastError(), juce::String ("$octave takes a whole number, not \"3.5\""));
            }
        }

        beginTest ("empty or whitespace text is not a number; spaces around a number are trimmed");
        {
            Rig r;
            const auto nbsp = juce::String::charToString ((juce::juce_wchar) 0x00A0);
            const auto ideographic = juce::String::charToString ((juce::juce_wchar) 0x3000);
            r.h.load ("root = Stack([e, s, n, i, t])\n"
                      "e = Button(\"E\", @Set($cutoff, \"\"))\n"
                      "s = Button(\"S\", @Set($cutoff, \"  \"))\n"
                      "n = Button(\"N\", @Set($cutoff, \"" + nbsp + "\"))\n"
                      "i = Button(\"I\", @Set($cutoff, \"" + ideographic + nbsp + "\"))\n"
                      "t = Button(\"T\", @Set($cutoff, \"" + nbsp + "1300 \"))\n");
            r.log.clear();

            for (auto* statement : { "e", "s", "n", "i" })
            {
                r.click (statement);
                expectEquals (r.processor.cutoff->get(), 1000.0f, juce::String (statement) + ": empty text is not a number");
                expectEquals ((int) r.h.panel.runtime().actionErrors().size(), 1, diagnosticsText (r.h.panel.runtime().actionErrors()));
            }

            expectEquals (r.log.changes.load(), 0);
            r.click ("t");
            expectWithinAbsoluteError (r.processor.cutoff->get(), 1300.0f, 0.1f, "spaces around a number are trimmed");
        }

        beginTest ("a number beyond float range is clamped, not cast (1e39)");
        {
            Rig r;
            r.h.load ("root = Stack([t, n, m])\n"
                      "t = Button(\"T\", @Set($cutoff, \"1e39\"))\n"
                      "n = Button(\"N\", @Set($cutoff, -1e39))\n"
                      "m = Button(\"M\", @Set($octave, 1e39))\n");
            r.click ("t");
            expectEquals (r.processor.cutoff->get(), 20000.0f, "clamped to the top of the range");
            r.click ("n");
            expectEquals (r.processor.cutoff->get(), 20.0f, "and the bottom");
            r.click ("m");
            expectEquals (r.processor.octave->get(), 2, "an int parameter too");
        }

        beginTest ("typing one key at a time into a bound Input (R16)");
        {
            Rig r;
            r.h.load ("root = Stack([c, x])\n"
                      "c = Input(\"c\", \"\", \"text\", {}, $cutoff)\n"
                      "x = Input(\"x\", \"\", \"text\", {}, $mix)\n");
            auto* cutoff = fmEditor (r.h.at ("c"));
            auto* mix = fmEditor (r.h.at ("x"));
            expect (cutoff != nullptr && mix != nullptr);

            if (cutoff != nullptr && mix != nullptr)
            {
                // "1" is below the range (20): the parameter clamps, and the field must keep what the person typed.
                typeKeys (r.h, *cutoff, "1200", [this, cutoff] (const juce::String& typed)
                {
                    expectEquals (cutoff->getText(), typed, "the field keeps each key");
                });
                expectWithinAbsoluteError (r.processor.cutoff->get(), 1200.0f, 0.1f, "1200, not 20000");
                expectEquals (cutoff->getText(), juce::String ("1200"));
                blur (r.h, *cutoff);
                expectEquals (cutoff->getText(), openui::lang::toJsString (r.state ("$cutoff")), "after blur: the store's value");

                typeKeys (r.h, *mix, "0.5", [this, mix] (const juce::String& typed)
                {
                    expectEquals (mix->getText(), typed, "the decimal point stays");
                });
                expectWithinAbsoluteError (r.processor.mix->get(), 0.5f, 1.0e-6f);
                blur (r.h, *mix);
                expectEquals (mix->getText(), juce::String ("0.5"));

                // A host change while the person is typing waits for the blur.
                typeKeys (r.h, *cutoff, "15");
                r.processor.cutoff->setValueNotifyingHost (r.processor.cutoff->convertTo0to1 (500.0f));
                fmPump();
                r.h.panel.flushForTesting();
                expectWithinAbsoluteError ((double) r.state ("$cutoff"), 500.0, 0.1, "the store follows the host");
                expectEquals (cutoff->getText(), juce::String ("15"), "the typed text stays while the person is in the field");
                blur (r.h, *cutoff);
                expectEquals (cutoff->getText(), openui::lang::toJsString (r.state ("$cutoff")), "after blur: the host's value");

                // Enter ends the edit too.
                typeKeys (r.h, *cutoff, "abc");
                cutoff->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
                fmPump();
                r.h.panel.flushForTesting();
                expectEquals (cutoff->getText(), openui::lang::toJsString (r.state ("$cutoff")), "after Enter: the store's value");
            }
        }
    }
};

static BridgeTests bridgeTests;
