#include "ChoiceTestHelpers.h"
#include "FormTestHarness.h"
#include "FakeBindings.h"

using namespace openui::formtest;
using openui::choicetest::chJson;
using openui::choicetest::chButtons;
using openui::choicetest::chCombos;

namespace
{
    const char* const program = "$pad1_res = 0.2\n"
                                "root = Slider(\"s\", \"continuous\", 0, 10, 1, [0], \"Res\", {}, $pad1_res)\n";

    const char* const selectProgram = "$synth1_osc1_wave = \"Saw\"\n"
                                      "root = Select(\"w\", [SelectItem(\"a\", \"A\")], \"\", {}, $synth1_osc1_wave)\n";
    const char* const switchProgram = "$modes = {}\n"
                                      "root = SwitchGroup(\"modes\", [SwitchItem(\"1988 mode\", \"\", \"pads_lofi\")], \"clear\", $modes)\n";
    const char* const switchTrueProgram = "$modes = {pads_lofi: true}\n"
                                          "root = SwitchGroup(\"modes\", [SwitchItem(\"1988 mode\", \"\", \"pads_lofi\")], \"clear\", $modes)\n";
    const char* const twoSwitchProgram = "$modes = {}\n"
                                         "root = SwitchGroup(\"modes\", [SwitchItem(\"1988 mode\", \"\", \"pads_lofi\"), SwitchItem(\"Cap\", \"\", \"pads_cap\")], \"clear\", $modes)\n";

    juce::Label* labelWithId (juce::Component* c, const juce::String& id)
    {
        if (c == nullptr)
            return nullptr;

        if (auto* l = dynamic_cast<juce::Label*> (c); l != nullptr && l->getComponentID() == id)
            return l;

        for (auto* child : c->getChildren())
            if (auto* l = labelWithId (child, id))
                return l;

        return nullptr;
    }
}

struct BoundControlTests : juce::UnitTest
{
    BoundControlTests() : juce::UnitTest ("Bound controls", "render") {}

    void runTest() override
    {
        beginTest ("range from the binding");
        {
            FakeBindings fb;
            fb.describeNumber ("$pad1_res", 0.0, 1.0, 0.001);
            FmHarness h;
            h.panel.setValueBindings (&fb);
            h.load (program);
            auto* slider = fmFind<juce::Slider> (h.at ("root"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                expectEquals (slider->getMinimum(), 0.0);
                expectEquals (slider->getMaximum(), 1.0);
                slider->setValue (0.375, juce::dontSendNotification);
                expectWithinAbsoluteError (slider->getValue(), 0.375, 1.0e-9);
                expectEquals (fb.count ("connect"), 1);
            }
        }

        beginTest ("live drag");
        {
            FakeBindings fb;
            fb.describeNumber ("$pad1_res", 0.0, 1.0, 0.001);
            FmHarness h;
            h.panel.setValueBindings (&fb);
            h.load (program);
            auto* slider = fmFind<juce::Slider> (h.at ("root"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                fb.log.clear();
                slider->onDragStart();
                slider->setValue (0.3, juce::sendNotificationSync);
                slider->setValue (0.5, juce::sendNotificationSync);
                slider->setValue (0.7, juce::sendNotificationSync);
                slider->onDragEnd();
                const juce::StringArray expected { "begin", "move:0.300", "move:0.500", "move:0.700", "end" };
                expectEquals (juce::StringArray (fb.log.data(), (int) fb.log.size()).joinIntoString (","), expected.joinIntoString (","));
                expectEquals (fb.count ("complete"), 0);
            }
        }

        beginTest ("key change is one complete");
        {
            FakeBindings fb;
            fb.describeNumber ("$pad1_res", 0.0, 1.0, 0.01);
            FmHarness h;
            h.panel.setValueBindings (&fb);
            h.load (program);
            auto* slider = fmFind<juce::Slider> (h.at ("root"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                fb.log.clear();
                expect (slider->keyPressed (juce::KeyPress (juce::KeyPress::rightKey)));
                expectEquals (fb.count ("complete"), 1);
                expectEquals (fb.count ("begin"), 0);
                expectEquals (fb.count ("move"), 0);
                expectEquals (fb.count ("end"), 0);
            }
        }

        beginTest ("host change shows without echo");
        {
            FakeBindings fb;
            fb.describeNumber ("$pad1_res", 0.0, 1.0, 0.001);
            FmHarness h;
            h.panel.setValueBindings (&fb);
            h.load (program);
            auto* slider = fmFind<juce::Slider> (h.at ("root"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                fb.log.clear();
                fb.push ("$pad1_res", 0.8);
                expectWithinAbsoluteError (slider->getValue(), 0.8, 1.0e-9);
                expectEquals (fb.count ("move"), 0);
                expectEquals (fb.count ("complete"), 0);
                expectEquals (fb.count ("begin"), 0);
            }
        }

        beginTest ("value text from the binding");
        {
            FakeBindings fb;
            fb.describeNumber ("$pad1_res", 0.0, 1.0, 0.001);
            fb.described["$pad1_res"].toText = [] (double) { return juce::String ("1.2 kHz"); };
            FmHarness h;
            h.panel.setValueBindings (&fb);
            h.load (program);
            auto* box = labelWithId (h.at ("root"), "boxA");
            expect (box != nullptr);

            if (box != nullptr)
                expectEquals (box->getText(), juce::String ("1.2 kHz"));

            if (auto* slider = fmFind<juce::Slider> (h.at ("root")))
                expectEquals (slider->getTextFromValue (0.5), juce::String ("1.2 kHz"));
        }

        beginTest ("identity kept");
        {
            FakeBindings fb;
            fb.describeNumber ("$pad1_res", 0.0, 1.0, 0.001);
            fb.describeNumber ("$pad2_res", 0.0, 1.0, 0.001);
            FmHarness h;
            h.load (program);
            auto* before = h.at ("root");
            expect (before != nullptr);
            auto* slider = fmFind<juce::Slider> (before);
            expectEquals (slider->getMaximum(), 10.0, "unbound range before the host binds");

            h.panel.setValueBindings (&fb);
            expect (h.at ("root") == before, "same component after the host sets bindings");
            expectEquals (slider->getMaximum(), 1.0, "range from the binding now");
            expectEquals (fb.liveConnections, 1);

            h.patch ("$pad2_res = 0.5\nroot = Slider(\"s\", \"continuous\", 0, 10, 1, [0], \"Res\", {}, $pad2_res)\n");
            expect (h.at ("root") == before, "same component after the program rebinds");
            expectEquals (fb.liveConnections, 1, "the old connection is gone");
            expectEquals (fb.count ("disconnect:$pad1_res"), 1);
            expectEquals (fb.count ("connect:$pad2_res"), 1);
        }

        beginTest ("re-parse during a bound drag");
        {
            FakeBindings fb;
            fb.describeNumber ("$pad1_res", 0.0, 1.0, 0.001);
            FmHarness h;
            h.panel.setValueBindings (&fb);
            h.load (program);
            auto* before = h.at ("root");
            auto* slider = fmFind<juce::Slider> (before);
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                fb.log.clear();
                slider->onDragStart();
                slider->setValue (0.3, juce::sendNotificationSync);
                h.patch ("root = Slider(\"s\", \"continuous\", 0, 10, 1, [0], \"Res two\", {}, $pad1_res)\n");
                slider->setValue (0.6, juce::sendNotificationSync);
                slider->onDragEnd();
                expect (h.at ("root") == before, "same component");
                expectEquals (fb.count ("begin"), 1);
                expectEquals (fb.count ("end"), 1);
                expectEquals (fb.count ("move"), 2);
                expectEquals (fb.count ("connect"), 0, "no reconnect");
                expectWithinAbsoluteError (slider->getValue(), 0.6, 1.0e-9);
            }
        }

        beginTest ("falls back to unbound when the binding goes away");
        {
            FakeBindings fb;
            fb.describeNumber ("$pad1_res", 0.0, 1.0, 0.001);
            FmHarness h;
            h.panel.setValueBindings (&fb);
            h.load (program);
            auto* before = h.at ("root");
            auto* slider = fmFind<juce::Slider> (before);
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                expectEquals (slider->getMaximum(), 1.0);
                h.panel.setValueBindings (nullptr);
                expectEquals (fb.liveConnections, 0, "the connection is dropped before the host may delete the bindings");
                expect (h.at ("root") == before);
                expectEquals (slider->getMaximum(), 10.0, "the program's own range again");

                fb.log.clear();
                slider->onDragStart();
                slider->setValue (4.0, juce::sendNotificationSync);
                slider->onDragEnd();
                fmPump();
                h.panel.flushForTesting();
                expectEquals ((int) fb.log.size(), 0, "nothing reaches the old bindings");
                expectEquals (chJson (h.state ("$pad1_res")), chJson (juce::var (juce::Array<juce::var> { 4.0 })),
                              "the unbound path writes the store as before");
            }

            h.panel.setValueBindings (&fb);
            expectEquals (fb.liveConnections, 1, "bound again");
            h.patch ("root = Slider(\"s\", \"continuous\", 0, 10, 1, [0], \"Res\", {}, $nothing)\n$nothing = 1\n");
            expectEquals (fb.liveConnections, 0, "a name the bindings do not describe is unbound");
            expect (h.at ("root") == before);
        }

        beginTest ("destroyed mid-drag: one begin, one end, nothing after");
        {
            FakeBindings fb;
            fb.describeNumber ("$pad1_res", 0.0, 1.0, 0.001);
            auto h = std::make_unique<FmHarness>();
            h->panel.setValueBindings (&fb);
            h->load (program);
            auto* slider = fmFind<juce::Slider> (h->at ("root"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                fb.log.clear();
                slider->onDragStart();
                slider->setValue (0.4, juce::sendNotificationSync);
                h.reset();
                const juce::StringArray expected { "begin", "move:0.400", "end", "disconnect:$pad1_res" };
                expectEquals (juce::StringArray (fb.log.data(), (int) fb.log.size()).joinIntoString (","), expected.joinIntoString (","));
                expectEquals (fb.liveConnections, 0);
            }
        }

        beginTest ("toText follows a new host with the same range, and a rebind");
        {
            auto a = std::make_unique<FakeBindings>();
            a->describeNumber ("$pad1_res", 0.0, 1.0, 0.001);
            a->described["$pad1_res"].toText = [tag = juce::String ("A")] (double) { return tag; };
            FakeBindings b;
            b.describeNumber ("$pad1_res", 0.0, 1.0, 0.001);
            b.described["$pad1_res"].toText = [tag = juce::String ("B")] (double) { return tag; };
            b.describeNumber ("$pad2_res", 0.0, 1.0, 0.001);
            b.described["$pad2_res"].toText = [tag = juce::String ("C")] (double) { return tag; };

            FmHarness h;
            h.panel.setValueBindings (a.get());
            h.load (program);
            auto* slider = fmFind<juce::Slider> (h.at ("root"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                expectEquals (slider->getTextFromValue (0.5), juce::String ("A"));
                h.panel.setValueBindings (&b);
                a.reset();   // the contract allows it now
                expectEquals (slider->getTextFromValue (0.5), juce::String ("B"), "the popup uses the new host's text");
                expectEquals (labelWithId (h.at ("root"), "boxA")->getText(), juce::String ("B"));

                h.patch ("$pad2_res = 0.5\nroot = Slider(\"s\", \"continuous\", 0, 10, 1, [0], \"Res\", {}, $pad2_res)\n");
                expectEquals (slider->getTextFromValue (0.5), juce::String ("C"), "a rebind with the same range takes the new text");
            }
        }

        beginTest ("select shows the parameter's choices");
        {
            FakeBindings fb;
            fb.describeChoice ("$synth1_osc1_wave", { "Saw", "Square", "Sine" });
            FmHarness h;
            h.panel.setValueBindings (&fb);
            h.load (selectProgram);
            auto combos = chCombos (h.at ("root"));
            expectEquals ((int) combos.size(), 1);

            if (! combos.empty())
            {
                auto* combo = combos.front();
                expectEquals (combo->getNumItems(), 3);
                expectEquals (combo->getItemText (0), juce::String ("Saw"));
                expectEquals (combo->getItemText (1), juce::String ("Square"));
                expectEquals (combo->getItemText (2), juce::String ("Sine"));
                expectEquals (fb.count ("connect"), 1);

                fb.log.clear();
                combo->setSelectedId (2, juce::sendNotificationSync);   // Square
                expectEquals (fb.count ("complete"), 1);
                expectEquals (fb.log.empty() ? juce::String() : fb.log.front(), juce::String ("complete:Square"));

                fb.log.clear();
                fb.push ("$synth1_osc1_wave", "Sine");
                expectEquals (combo->getText(), juce::String ("Sine"));
                expectEquals (fb.count ("complete"), 0, "a host change is not echoed");
            }
        }

        beginTest ("select falls back when the name stops being described");
        {
            FakeBindings fb;
            fb.describeChoice ("$synth1_osc1_wave", { "Saw", "Square", "Sine" });
            FmHarness h;
            h.panel.setValueBindings (&fb);
            h.load (selectProgram);
            auto* before = h.at ("root");
            h.panel.setValueBindings (nullptr);
            expectEquals (fb.liveConnections, 0);
            expect (h.at ("root") == before, "same component");
            auto combos = chCombos (h.at ("root"));

            if (! combos.empty())
            {
                expectEquals (combos.front()->getNumItems(), 1, "the model's own item is back");
                expectEquals (combos.front()->getItemText (0), juce::String ("A"));
            }

            h.panel.setValueBindings (&fb);
            combos = chCombos (h.at ("root"));
            expectEquals (fb.liveConnections, 1, "and a rebind connects again");

            if (! combos.empty())
                expectEquals (combos.front()->getNumItems(), 3);
        }

        beginTest ("switch item binds by name");
        {
            FakeBindings fb;
            fb.describeToggle ("pads_lofi");
            FmHarness h;
            h.panel.setValueBindings (&fb);
            h.load (switchProgram);
            auto buttons = chButtons (h.at ("root"));
            expectEquals ((int) buttons.size(), 1);

            if (! buttons.empty())
            {
                expectEquals (fb.count ("connect"), 1);
                expectEquals (fb.log.empty() ? juce::String() : fb.log.front(), juce::String ("connect:pads_lofi"));
                fb.log.clear();
                buttons.front()->triggerClick();
                openui::choicetest::chClick (h, nullptr);
                expectEquals (fb.count ("complete"), 1);
                expectEquals (fb.log.empty() ? juce::String() : fb.log.front(), juce::String ("complete:true"));
                expect ((bool) h.state ("$modes")["pads_lofi"], "the record follows the click");
                expect (buttons.front()->getToggleState());

                fb.log.clear();
                fb.push ("pads_lofi", false);
                expect (! buttons.front()->getToggleState(), "the host unticks it");
                expectEquals (fb.count ("complete"), 0, "no echo");
                openui::choicetest::chClick (h, nullptr);
                expect (h.state ("$modes")["pads_lofi"].isBool() && ! (bool) h.state ("$modes")["pads_lofi"],
                        "and the record follows the host");
            }
        }

        beginTest ("switch item shows the host's value at load, and the record follows it");
        {
            FakeBindings fb;
            fb.describeToggle ("pads_lofi");
            fb.values["pads_lofi"] = true;
            FmHarness h;
            h.panel.setValueBindings (&fb);
            h.load (switchProgram);   // declares $modes = {}
            auto buttons = chButtons (h.at ("root"));
            expectEquals ((int) buttons.size(), 1);

            if (! buttons.empty())
            {
                expect (buttons.front()->getToggleState(), "ticked: the host has 1988 mode on");
                openui::choicetest::chClick (h, nullptr);
                expect (h.state ("$modes")["pads_lofi"].isBool() && (bool) h.state ("$modes")["pads_lofi"], "the record says so");
                expect (buttons.front()->getToggleState(), "still ticked after the record settles");
                expectEquals (fb.count ("complete"), 0, "nothing sent to the host");
            }
        }

        beginTest ("switch item: the host wins over a record that says otherwise");
        {
            FakeBindings fb;
            fb.describeToggle ("pads_lofi");
            fb.values["pads_lofi"] = false;
            FmHarness h;
            h.panel.setValueBindings (&fb);
            h.load (switchTrueProgram);   // declares $modes = {pads_lofi: true}
            auto buttons = chButtons (h.at ("root"));
            expectEquals ((int) buttons.size(), 1);

            if (! buttons.empty())
            {
                expect (! buttons.front()->getToggleState(), "unticked: the parameter is off");
                openui::choicetest::chClick (h, nullptr);
                expect (h.state ("$modes")["pads_lofi"].isBool() && ! (bool) h.state ("$modes")["pads_lofi"], "the record is corrected");
                h.panel.setState ("$modes", [] { juce::DynamicObject::Ptr o = new juce::DynamicObject(); o->setProperty ("pads_lofi", true); return juce::var (o.get()); }());
                openui::choicetest::chClick (h, nullptr);
                expect (! buttons.front()->getToggleState(), "a later record write does not move a bound item");
                expect (h.state ("$modes")["pads_lofi"].isBool() && ! (bool) h.state ("$modes")["pads_lofi"], "and the record is put back");
                expectEquals (fb.count ("complete"), 0, "nothing sent to the host");
            }
        }

        beginTest ("unbound items unchanged");
        {
            FakeBindings fb;
            fb.describeToggle ("something_else");
            FmHarness h;
            h.panel.setValueBindings (&fb);
            h.load (switchProgram);
            auto buttons = chButtons (h.at ("root"));
            expectEquals ((int) buttons.size(), 1);
            expectEquals (fb.liveConnections, 0);

            if (! buttons.empty())
            {
                buttons.front()->triggerClick();
                openui::choicetest::chClick (h, nullptr);
                expectEquals (fb.count ("complete"), 0);
                expect ((bool) h.state ("$modes")["pads_lofi"], "an unbound item writes the record as before");
            }
        }

        beginTest ("switch connections follow the host and the items, never outlive the bindings");
        {
            FakeBindings fb;
            fb.describeToggle ("pads_lofi");
            fb.describeToggle ("pads_cap");
            FmHarness h;
            h.load (twoSwitchProgram);
            auto* before = h.at ("root");
            expectEquals (fb.liveConnections, 0);
            h.panel.setValueBindings (&fb);
            expect (h.at ("root") == before, "same component after the host binds");
            expectEquals (fb.liveConnections, 2, "one connection per bound item");

            h.patch (switchProgram);
            expect (h.at ("root") == before, "same component after the items change");
            expectEquals (fb.liveConnections, 1, "the removed item's connection is gone");

            h.panel.setValueBindings (nullptr);
            expectEquals (fb.liveConnections, 0, "dropping the bindings drops every connection at once");
            auto buttons = chButtons (h.at ("root"));

            if (! buttons.empty())
            {
                fb.log.clear();
                buttons.front()->triggerClick();
                openui::choicetest::chClick (h, nullptr);
                expectEquals (fb.count ("complete"), 0, "unbound again: nothing goes to the old host");
            }
        }

        beginTest ("a control with no runtime still drops its connection");
        {
            // A Panel's controls always have a runtime once updated; the drop must not depend on it (Ruling T5-d), so the
            // order in bindingsChanged is what is tested, through the null case above. Here: dropping twice is harmless.
            FakeBindings fb;
            fb.describeNumber ("$pad1_res", 0.0, 1.0, 0.001);
            FmHarness h;
            h.panel.setValueBindings (&fb);
            h.load (program);
            h.panel.setValueBindings (nullptr);
            h.panel.setValueBindings (nullptr);
            expectEquals (fb.liveConnections, 0);
        }
    }
};

static BoundControlTests boundControlTests;
