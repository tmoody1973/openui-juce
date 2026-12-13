#include "ChoiceTestHelpers.h"

#include <openui_juce/components/SwitchLookAndFeel.h>

using namespace openui;
using namespace openui::formtest;
using namespace openui::choicetest;

// Task 10: CheckBoxGroup, RadioGroup, SwitchGroup, Chips and OptionCards (the Slider's tests are in SliderTests.cpp).

namespace
{
    const char* const chBoxesPlain =
        "root = Form(\"f\", Buttons([]), [g])\n"
        "g = CheckBoxGroup(\"g\", [CheckBoxItem(\"A\", \"\", \"a\"), CheckBoxItem(\"B\", \"\", \"b\")])\n";

    const char* const chBoxes =
        "root = Form(\"f\", Buttons([Button(\"Go\", @ToAssistant(\"go\"))]), [fc])\n"
        "fc = FormControl(\"Pick\", g)\n"
        "g = CheckBoxGroup(\"g\", [CheckBoxItem(\"A\", \"\", \"a\"), CheckBoxItem(\"B\", \"\", \"b\")], {required: true})\n";
}

struct ChoiceTests : juce::UnitTest
{
    ChoiceTests() : juce::UnitTest ("Choices", "render") {}

    void runTest() override
    {
        beginTest ("all eleven choice and slider components are registered exactly as the vendored library has them");
        {
            const auto registry = fmRegistry();
            const auto spec = registry.librarySpec();
            const auto vendored = juce::JSON::parse (juce::String::fromUTF8 (embedded::standardLibraryJson, embedded::standardLibraryJsonSize));

            for (const char* name : { "Slider", "CheckBoxGroup", "CheckBoxItem", "RadioGroup", "RadioItem", "SwitchGroup",
                                      "SwitchItem", "Chips", "ChipItem", "OptionCards", "OptionCard" })
            {
                expect (registry.find (name, spec) != nullptr, juce::String (name) + " is found in its own library spec");
                expectEquals (spec["components"][juce::Identifier (name)]["signature"].toString(),
                              vendored["components"][juce::Identifier (name)]["signature"].toString(), juce::String (name) + " signature");
                expectEquals (spec["components"][juce::Identifier (name)]["description"].toString(),
                              vendored["components"][juce::Identifier (name)]["description"].toString(), juce::String (name) + " description");
            }
        }

        beginTest ("CheckBoxGroup: ticking one writes { a: true, b: false } (every item, as getAggregate does)");
        {
            FmHarness h;
            h.load (chBoxesPlain);
            auto buttons = chButtons (h.at ("g"));
            expectEquals ((int) buttons.size(), 2);

            if (buttons.size() == 2)
            {
                chClick (h, buttons[0]);
                const auto v = chValue (h, "f", "g");
                expect (v["a"].isBool() && (bool) v["a"], "a is true");
                expect (v["b"].isBool() && ! (bool) v["b"], "b is false, and present");
                expectEquals (fmField (h.formState ("f"), "f", "g")["componentType"].toString(), juce::String ("checkboxgroup"));
            }
        }

        beginTest ("CheckBoxGroup: defaultChecked is shown, never written, and a bound $var is shown");
        {
            FmHarness h;
            h.load ("$g = {a: false, b: true}\n"
                    "root = Stack([CheckBoxGroup(\"g\", [CheckBoxItem(\"A\", \"\", \"a\", true), CheckBoxItem(\"B\", \"\", \"b\")], {}, $g)])\n");
            auto buttons = chButtons (h.at ("root/children/0"));
            expectEquals ((int) buttons.size(), 2);

            if (buttons.size() == 2)
            {
                expect (! buttons[0]->getToggleState(), "the stored false beats defaultChecked");
                expect (buttons[1]->getToggleState());
                chClick (h, buttons[0]);
                expect ((bool) h.state ("$g")["a"] && (bool) h.state ("$g")["b"], "a bound group writes its $var");
            }

            FmHarness d;
            d.load ("root = Form(\"f\", Buttons([]), [g])\n"
                    "g = CheckBoxGroup(\"g\", [CheckBoxItem(\"A\", \"\", \"a\", true), CheckBoxItem(\"B\", \"\", \"b\")])\n");
            const auto v = chValue (d, "f", "g");
            expect (fmField (d.formState ("f"), "f", "g").isVoid(), "defaultChecked is shown, not written: " + chJson (v));
            auto shown = chButtons (d.at ("g"));
            expect (shown.size() == 2 && shown[0]->getToggleState() && ! shown[1]->getToggleState(), "and A shows ticked");
        }

        beginTest ("CheckBoxGroup required: nothing ticked fails (an empty value), one ticked passes, un-ticking fails again");
        {
            FmHarness h;
            h.load (chBoxes);
            auto buttons = chButtons (h.at ("g"));
            expectEquals ((int) buttons.size(), 2);

            if (buttons.size() == 2)
            {
                fmClick (h, h.at ("root/buttons/buttons/0"));
                expectEquals ((int) h.events.size(), 0, "nothing ticked: no event");
                expectEquals (fmHint (h.at ("fc")), juce::String ("This field is required"));
                chClick (h, buttons[0]);
                expectEquals (fmHint (h.at ("fc")), juce::String(), "ticking clears the error at once");
                fmClick (h, h.at ("root/buttons/buttons/0"));
                expectEquals ((int) h.events.size(), 1, "one ticked: sent");
                chClick (h, buttons[0]);
                expectEquals (fmHint (h.at ("fc")), juce::String ("This field is required"), "un-ticked: fails at once");
                fmClick (h, h.at ("root/buttons/buttons/0"));
                expectEquals ((int) h.events.size(), 1, "and does not send");
            }

            juce::DynamicObject::Ptr allFalse = new juce::DynamicObject();
            allFalse->setProperty ("a", false);
            expect (! lang::firstFailingRule (juce::var (allFalse.get()), juce::JSON::parse ("{\"required\": true}")).has_value(),
                    "spec 5.4 itself is untouched: { a: false } is not empty, so it passes");
        }

        beginTest ("RadioGroup: choosing an item writes its value and clears the others");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [g])\n"
                    "g = RadioGroup(\"r\", [RadioItem(\"X\", \"\", \"x\"), RadioItem(\"Y\", \"\", \"y\")], \"x\")\n");
            auto buttons = chButtons (h.at ("g"));
            expectEquals ((int) buttons.size(), 2);

            if (buttons.size() == 2)
            {
                expect (fmField (h.formState ("f"), "f", "r").isVoid(), "defaultValue is shown, not written");
                expect (buttons[0]->getToggleState() && ! buttons[1]->getToggleState());
                chClick (h, buttons[1]);
                expectEquals (chValue (h, "f", "r").toString(), juce::String ("y"));
                expect (! buttons[0]->getToggleState() && buttons[1]->getToggleState(), "the others are cleared");
                expectEquals (fmField (h.formState ("f"), "f", "r")["componentType"].toString(), juce::String ("radiogroup"));
            }
        }

        beginTest ("RadioGroup: a bound $var moves the choice, and a pick writes it");
        {
            FmHarness h;
            h.load ("$r = \"y\"\nroot = Stack([RadioGroup(\"r\", [RadioItem(\"X\", \"\", \"x\"), RadioItem(\"Y\", \"\", \"y\")], \"x\", {}, $r),"
                    " Button(\"X\", @Set($r, \"x\"))])\n");
            auto buttons = chButtons (h.at ("root/children/0"));
            expectEquals ((int) buttons.size(), 2);

            if (buttons.size() == 2)
            {
                expect (buttons[1]->getToggleState(), "bound value y beats defaultValue x");
                fmClick (h, h.at ("root/children/1"));
                expect (buttons[0]->getToggleState() && ! buttons[1]->getToggleState(), "@Set moves it");
                chClick (h, buttons[1]);
                expectEquals (h.state ("$r").toString(), juce::String ("y"));
            }
        }

        beginTest ("SwitchGroup: its toggles draw as switches (the look's drawToggleButton is called), and write like a checkbox group");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [g])\n"
                    "g = SwitchGroup(\"g\", [SwitchItem(\"Wifi\", \"Radio on\", \"wifi\"), SwitchItem(\"Bt\", \"\", \"bt\", true)])\n");
            auto buttons = chButtons (h.at ("g"));
            expectEquals ((int) buttons.size(), 2);

            if (buttons.size() == 2)
            {
                auto* look = dynamic_cast<render::SwitchLookAndFeel*> (&buttons[0]->getLookAndFeel());
                expect (look != nullptr, "the toggle uses the SwitchLookAndFeel");

                if (look != nullptr)
                {
                    juce::Image image (juce::Image::ARGB, 420, 100, true);
                    juce::Graphics g (image);
                    h.at ("g")->paintEntireComponent (g, true);
                    expect (look->switchDraws >= 2, "both rows drew as switches: " + juce::String (look->switchDraws));
                    expectEquals (look->radioDraws + look->boxDraws, 0, "and not as a tick box or radio");
                }

                chClick (h, buttons[0]);
                const auto v = chValue (h, "f", "g");
                expect ((bool) v["wifi"] && (bool) v["bt"], "wifi ticked, bt default on: " + chJson (v));
                expectEquals (fmField (h.formState ("f"), "f", "g")["componentType"].toString(), juce::String ("switchgroup"));
            }
        }

        beginTest ("RadioGroup and CheckBoxGroup rows draw as a radio and a tick box");
        {
            FmHarness h;
            h.load ("root = Stack([RadioGroup(\"r\", [RadioItem(\"X\", \"\", \"x\")]), CheckBoxGroup(\"c\", [CheckBoxItem(\"A\", \"\", \"a\")])])\n");
            juce::Image image (juce::Image::ARGB, 420, 200, true);
            juce::Graphics g (image);
            h.panel.paintEntireComponent (g, true);
            auto* r = dynamic_cast<render::SwitchLookAndFeel*> (&chButtons (h.at ("root/children/0"))[0]->getLookAndFeel());
            auto* c = dynamic_cast<render::SwitchLookAndFeel*> (&chButtons (h.at ("root/children/1"))[0]->getLookAndFeel());
            expect (r != nullptr && r->radioDraws >= 1, "radio");
            expect (c != nullptr && c->boxDraws >= 1, "box");
        }

        beginTest ("Chips: multiple stores a list, componentType is \"Chips\", an empty selection is a stored empty list");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [c])\n"
                    "c = Chips(\"c\", \"multiple\", [ChipItem(\"a\", \"Alpha\"), ChipItem(\"b\", \"Beta\")])\n");
            auto pills = chButtons (h.at ("c"));
            expectEquals ((int) pills.size(), 2);

            if (pills.size() == 2)
            {
                chClick (h, pills[1]);
                chClick (h, pills[0]);
                expectEquals (chJson (chValue (h, "f", "c")), chJson (juce::JSON::parse ("[\"b\", \"a\"]")), "in the order chosen");
                expectEquals (fmField (h.formState ("f"), "f", "c")["componentType"].toString(), juce::String ("Chips"));
                chClick (h, pills[1]);
                expectEquals (chJson (chValue (h, "f", "c")), chJson (juce::JSON::parse ("[\"a\"]")), "a second click removes");
                chClick (h, pills[0]);
                expectEquals (chJson (chValue (h, "f", "c")), chJson (juce::JSON::parse ("[]")), "none chosen: []");
            }
        }

        beginTest ("Chips: single stores a string, and a click on the chosen chip clears it (undefined)");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [c])\n"
                    "c = Chips(\"c\", \"single\", [ChipItem(\"a\", \"Alpha\"), ChipItem(\"b\", \"Beta\")])\n");
            auto pills = chButtons (h.at ("c"));
            expectEquals ((int) pills.size(), 2);

            if (pills.size() == 2)
            {
                chClick (h, pills[0]);
                expectEquals (chValue (h, "f", "c").toString(), juce::String ("a"));
                chClick (h, pills[1]);
                expectEquals (chValue (h, "f", "c").toString(), juce::String ("b"), "replaces");
                expect (! pills[0]->getToggleState() && pills[1]->getToggleState());
                chClick (h, pills[1]);
                expect (chValue (h, "f", "c").isVoid(), "un-chosen single is undefined");
            }
        }

        beginTest ("OptionCards: single by default stores a string, multiple a list, componentType \"OptionCards\"");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [a, m])\n"
                    "a = OptionCards(\"one\", \"single\", [OptionCard(\"x\", \"X\", \"sub\"), OptionCard(\"y\", \"Y\")])\n"
                    "m = OptionCards(\"many\", \"multiple\", [OptionCard(\"x\", \"X\"), OptionCard(\"y\", \"Y\")])\n");
            auto one = chButtons (h.at ("a"));
            auto many = chButtons (h.at ("m"));
            expectEquals ((int) one.size() + (int) many.size(), 4);

            if (one.size() == 2 && many.size() == 2)
            {
                chClick (h, one[1]);
                chClick (h, many[0]);
                chClick (h, many[1]);
                expectEquals (chValue (h, "f", "one").toString(), juce::String ("y"));
                expectEquals (chJson (chValue (h, "f", "many")), chJson (juce::JSON::parse ("[\"x\", \"y\"]")));
                expectEquals (fmField (h.formState ("f"), "f", "one")["componentType"].toString(), juce::String ("OptionCards"));
            }
        }

        beginTest ("Chips and OptionCards: defaultValue is shown and never written, and a stored value survives a type-change rebuild");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [c])\n"
                    "c = Chips(\"c\", \"multiple\", [ChipItem(\"a\", \"A\"), ChipItem(\"b\", \"B\")], {}, [\"a\"])\n");
            expect (fmField (h.formState ("f"), "f", "c").isVoid(), "not written");
            auto pills = chButtons (h.at ("c"));
            expect (pills.size() == 2 && pills[0]->getToggleState() && ! pills[1]->getToggleState(), "but shown");

            if (pills.size() == 2)
                chClick (h, pills[1]);

            expectEquals (chJson (chValue (h, "f", "c")), chJson (juce::JSON::parse ("[\"a\", \"b\"]")));
            h.patch ("c = OptionCards(\"c\", \"multiple\", [OptionCard(\"a\", \"A\"), OptionCard(\"b\", \"B\")], {}, [\"a\"])\n");
            expectEquals (chJson (chValue (h, "f", "c")), chJson (juce::JSON::parse ("[\"a\", \"b\"]")),
                          "a type-change rebuild keeps what is stored");
            auto cards = chButtons (h.at ("c"));
            expectEquals ((int) cards.size(), 2);

            if (cards.size() == 2)
                expect (cards[0]->getToggleState() && cards[1]->getToggleState(), "and shows it");
        }

        beginTest ("Chips: a streaming program writes no default, and a click works while streaming (m3-rulings.md Ruling 14)");
        {
            FmHarness h;
            h.panel.push ("root = Form(\"f\", Buttons([]), [c])\n"
                          "c = Chips(\"c\", \"multiple\", [ChipItem(\"a\", \"A\"), ChipItem(\"b\", \"B\")], {}, [\"a\"])\n");
            h.panel.flushForTesting();
            expect (chValue (h, "f", "c").isVoid(), "no default while streaming");
            auto pills = chButtons (h.at ("c"));
            expectEquals ((int) pills.size(), 2);

            if (pills.size() == 2)
            {
                expect (pills[1]->isEnabled(), "enabled while streaming");
                chClick (h, pills[1]);
                expectEquals (chJson (chValue (h, "f", "c")), chJson (juce::JSON::parse ("[\"a\", \"b\"]")),
                              "the click wrote, on top of the default the chip showed (Chips/index.tsx:80)");
            }
        }

        beginTest ("Chips: items with an empty value are dropped, a disabled item is not clickable");
        {
            FmHarness h;
            h.load ("root = Chips(\"c\", \"multiple\", [ChipItem(\"\", \"none\"), ChipItem(\"a\", \"A\"), ChipItem(\"b\", \"B\", null, true)])\n");
            auto pills = chButtons (h.at ("root"));
            expectEquals ((int) pills.size(), 2, "the empty-value item is dropped");

            if (pills.size() == 2)
                expect (pills[0]->isEnabled() && ! pills[1]->isEnabled(), "the disabled item is disabled");
        }

        beginTest ("Chips and OptionCards validate at every toggle, and an empty selection fails required");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([Button(\"Go\", @ToAssistant(\"go\"))]), [fc])\n"
                    "fc = FormControl(\"Pick\", c)\n"
                    "c = OptionCards(\"c\", \"single\", [OptionCard(\"x\", \"X\"), OptionCard(\"y\", \"Y\")], {required: true})\n");
            auto cards = chButtons (h.at ("c"));
            expectEquals ((int) cards.size(), 2);

            if (cards.size() == 2)
            {
                fmClick (h, h.at ("root/buttons/buttons/0"));
                expectEquals ((int) h.events.size(), 0);
                expectEquals (fmHint (h.at ("fc")), juce::String ("This field is required"));
                chClick (h, cards[0]);
                expectEquals (fmHint (h.at ("fc")), juce::String(), "choosing clears it at once");
                chClick (h, cards[0]);
                expectEquals (fmHint (h.at ("fc")), juce::String ("This field is required"), "un-choosing fails at once");
            }
        }

        beginTest ("m3-rulings.md Ruling 16: after end(), no untouched choice control with a default has a formState entry");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [a, b, c, d, e, s])\n"
                    "a = CheckBoxGroup(\"a\", [CheckBoxItem(\"A\", \"\", \"a\", true)])\n"
                    "b = RadioGroup(\"b\", [RadioItem(\"X\", \"\", \"x\")], \"x\")\n"
                    "c = SwitchGroup(\"c\", [SwitchItem(\"S\", \"\", \"s\", true)])\n"
                    "d = Chips(\"d\", \"multiple\", [ChipItem(\"a\", \"A\")], {}, [\"a\"])\n"
                    "e = OptionCards(\"e\", \"single\", [OptionCard(\"a\", \"A\")], {}, \"a\")\n"
                    "s = Slider(\"s\", \"continuous\", 0, 100, 1, [30])\n");
            expectEquals (juce::JSON::toString (h.formState ("f"), true), juce::String ("{}"), "formState(f) is empty: nothing written at mount");
        }

        beginTest ("m3-rulings.md Ruling 16: a required RadioGroup with a defaultValue passes validation (it checks what is shown)");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([Button(\"Go\", @ToAssistant(\"go\"))]), [fc])\n"
                    "fc = FormControl(\"Pick\", g)\n"
                    "g = RadioGroup(\"r\", [RadioItem(\"X\", \"\", \"x\"), RadioItem(\"Y\", \"\", \"y\")], \"x\", {required: true})\n");
            fmClick (h, h.at ("root/buttons/buttons/0"));
            expectEquals ((int) h.events.size(), 1, "sent: the shown default satisfies required");
            expectEquals (fmHint (h.at ("fc")), juce::String());
        }

        beginTest ("Fix 2: a stored value of another shape is shown as stored, never replaced by the default (Slider, RadioGroup)");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [s, r])\n"
                    "s = Input(\"s\")\nr = Input(\"r\")\n");
            fmType (h, *fmEditor (h.at ("s")), "5");
            fmType (h, *fmEditor (h.at ("r")), "q");
            h.patch ("s = Slider(\"s\", \"continuous\", 0, 100, 1, [10])\n"
                     "r = RadioGroup(\"r\", [RadioItem(\"X\", \"\", \"x\"), RadioItem(\"Y\", \"\", \"y\")], \"x\")\n");
            auto* slider = fmFind<juce::Slider> (h.at ("s"));
            expect (slider != nullptr);

            if (slider != nullptr)
                expectEquals (slider->getValue(), 0.0, "[min], not the default 10 (index.tsx:27 `??` falls back only on null)");

            auto radios = chButtons (h.at ("r"));
            expect (radios.size() == 2 && ! radios[0]->getToggleState() && ! radios[1]->getToggleState(), "no radio shows the default x over a stored q");
            expectEquals (fmField (h.formState ("f"), "f", "s")["value"].toString(), juce::String ("5"), "and the entry is untouched");
        }

        beginTest ("Fix 2b: an entry whose value is void (an un-chosen single Chip) also keeps a RadioGroup's default from showing");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [c])\n"
                    "c = Chips(\"c\", \"single\", [ChipItem(\"x\", \"X\"), ChipItem(\"y\", \"Y\")])\n");
            auto pills = chButtons (h.at ("c"));

            if (pills.size() == 2)
            {
                chClick (h, pills[0]);
                chClick (h, pills[0]);   // chosen, then un-chosen: the entry is there, its value is void
            }

            h.patch ("c = RadioGroup(\"c\", [RadioItem(\"X\", \"\", \"x\"), RadioItem(\"Y\", \"\", \"y\")], \"x\")\n");
            auto radios = chButtons (h.at ("c"));
            expect (radios.size() == 2 && ! radios[0]->getToggleState() && ! radios[1]->getToggleState(), "the default x does not show over an entry");
        }

        beginTest ("Fix 3: a multiple Chips/OptionCards group with nothing chosen fails required (an empty list is empty)");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([Button(\"Go\", @ToAssistant(\"go\"))]), [fc])\n"
                    "fc = FormControl(\"Pick\", c)\n"
                    "c = OptionCards(\"c\", \"multiple\", [OptionCard(\"x\", \"X\"), OptionCard(\"y\", \"Y\")], {required: true})\n");
            fmClick (h, h.at ("root/buttons/buttons/0"));
            expectEquals ((int) h.events.size(), 0);
            expectEquals (fmHint (h.at ("fc")), juce::String ("This field is required"));
            auto cards = chButtons (h.at ("c"));

            if (cards.size() == 2)
            {
                chClick (h, cards[0]);
                chClick (h, cards[0]);
                expectEquals (fmHint (h.at ("fc")), juce::String ("This field is required"), "un-choosing the last one fails again");
            }
        }

        beginTest ("preferred sizes: a checkbox row is 24, a chip 34, cards grow with their text, and every item is a zero-size placeholder");
        {
            FmHarness h;
            h.load ("root = Stack([g, c, o, RadioItem(\"R\", \"\", \"r\"), ChipItem(\"a\", \"A\"), OptionCard(\"a\", \"A\"), CheckBoxItem(\"A\", \"\", \"a\"),"
                    " SwitchItem(\"S\", \"\", \"s\")])\n"
                    "g = CheckBoxGroup(\"g\", [CheckBoxItem(\"A\", \"\", \"a\"), CheckBoxItem(\"B\", \"\", \"b\")])\n"
                    "c = Chips(\"c\", \"multiple\", [ChipItem(\"a\", \"A\")])\n"
                    "o = OptionCards(\"o\", \"single\", [OptionCard(\"a\", \"A\"), OptionCard(\"b\", \"B\", \"a longer subtitle\")])\n");
            expectEquals (h.at ("g")->getPreferredHeight (400), 1 + 28 + 6 + 28 + 1, "border + two rows (2 + 24 line + 2) + gap");
            expectEquals (h.at ("c")->getPreferredHeight (400), 34);
            const auto cards = h.at ("o")->getPreferredHeight (700);
            expect (cards > 2 + 2 * 10 + 24, "a card is taller than one title line");
            expectEquals (h.at ("root/children/3")->getPreferredHeight (400), 0);
            expectEquals (h.at ("root/children/3")->getPreferredWidth (400), 0);
        }

        beginTest ("an OptionCards grid is 3 across when wide, 2 at <= 768 and 1 at <= 480");
        {
            FmHarness h;
            h.load ("root = OptionCards(\"o\", \"single\", [OptionCard(\"a\", \"A\"), OptionCard(\"b\", \"B\"), OptionCard(\"c\", \"C\")])\n");
            auto* o = h.at ("root");
            const auto one = o->getPreferredHeight (400);
            const auto two = o->getPreferredHeight (700);
            const auto three = o->getPreferredHeight (900);
            expect (one > two && two > three, "heights " + juce::String (one) + " > " + juce::String (two) + " > " + juce::String (three));
        }
    }
};

static ChoiceTests choiceTests;
