#include "FormTestHarness.h"
#include <openui_juce/components/FieldBase.h>

using namespace openui;
using namespace openui::formtest;

namespace
{
    const char* const fmContact =
        "root = Form(\"contact\", Buttons([Button(\"Send\", @ToAssistant(\"go\"))]), [fc])\n"
        "fc = FormControl(\"Email\", email, \"We never share it\")\n"
        "email = Input(\"email\", \"you@example.com\", \"text\", {required: true})\n";
}

struct FormTests : juce::UnitTest
{
    FormTests() : juce::UnitTest ("Forms", "render") {}

    void runTest() override
    {
        beginTest ("Form, FormControl, Input, TextArea, Select and SelectItem are registered exactly as the vendored library has them");
        {
            const auto registry = fmRegistry();
            const auto spec = registry.librarySpec();
            const auto vendored = juce::JSON::parse (juce::String::fromUTF8 (embedded::standardLibraryJson, embedded::standardLibraryJsonSize));

            for (const char* name : { "Form", "FormControl", "Input", "TextArea", "Select", "SelectItem" })
            {
                expect (registry.find (name, spec) != nullptr, juce::String (name) + " is found in its own library spec");
                expectEquals (spec["components"][juce::Identifier (name)]["signature"].toString(),
                              vendored["components"][juce::Identifier (name)]["signature"].toString(), juce::String (name) + " signature");
                expectEquals (spec["components"][juce::Identifier (name)]["description"].toString(),
                              vendored["components"][juce::Identifier (name)]["description"].toString(), juce::String (name) + " description");
            }
        }

        beginTest ("typing into a bound Input sets $name; @Set($name, \"z\") shows z");
        {
            FmHarness h;
            h.load ("$name = \"\"\nroot = Stack([Input(\"name\", \"Name\", \"text\", {}, $name), Button(\"Z\", @Set($name, \"z\"))])\n");
            auto* ed = fmEditor (h.at ("root/children/0"));
            expect (ed != nullptr, "the Input is a TextEditor");

            if (ed != nullptr)
            {
                fmType (h, *ed, "Tarik");
                expectEquals (h.state ("$name").toString(), juce::String ("Tarik"));
                // A real click on the Button takes the focus first (JUCE Buttons want it); a typed field holds its
                // text until it is left (Ruling R16), so the blur is part of the click.
                static_cast<juce::Component&> (*ed).focusLost (juce::Component::focusChangedByMouseClick);
                fmClick (h, h.at ("root/children/1"));
                expectEquals (ed->getText(), juce::String ("z"), "the store's new value is shown");
                expectEquals (h.state ("$name").toString(), juce::String ("z"));
            }
        }

        beginTest ("typing into an unbound Input inside Form contact makes formState (\"contact\") hold it");
        {
            FmHarness h;
            h.load (fmContact);
            auto* ed = fmEditor (h.at ("email"));
            expect (ed != nullptr);

            if (ed != nullptr)
            {
                fmType (h, *ed, "a@b.co");
                const auto field = fmField (h.formState ("contact"), "contact", "email");
                expectEquals (field["value"].toString(), juce::String ("a@b.co"));
                expectEquals (field["componentType"].toString(), juce::String ("input"), "the fixtures' componentType for Input");
            }
        }

        beginTest ("formState timing: a field, bound or not, appears only after its first write (Input/index.tsx: no write at mount)");
        {
            FmHarness h;
            h.load ("$n = \"preset\"\n"
                    "root = Form(\"f\", Buttons([]), [FormControl(\"A\", a), FormControl(\"B\", b)])\n"
                    "a = Input(\"a\")\nb = Input(\"b\", \"\", \"text\", {}, $n)\n");
            expectEquals (juce::JSON::toString (h.formState ("f"), true), juce::String ("{}"), "nothing registered at mount");

            if (auto* ed = fmEditor (h.at ("b")))
                fmType (h, *ed, "!");

            const auto fs = h.formState ("f");
            expectEquals (fmField (fs, "f", "b")["value"].toString(), juce::String ("preset!"), "the bound field reads its var");
            expect (fmField (fs, "f", "a").isVoid(), "the untouched field is still absent");
            expectEquals (h.state ("$n").toString(), juce::String ("preset!"));
        }

        beginTest ("a failed submit shows the rule's message under the FormControl; typing a valid value clears it (m3-rulings.md Ruling 1, real Form)");
        {
            FmHarness h;
            h.panel.push (fmContact);
            h.panel.flushForTesting();   // streaming: the field must not register yet (m3-rulings.md Ruling 10)
            h.panel.end();
            h.panel.flushForTesting();   // the context change that ends streaming registers it

            expectEquals (fmHint (h.at ("fc")), juce::String ("We never share it"), "the hint shows while there is no error");
            fmClick (h, h.at ("root/buttons/buttons/0"));
            expectEquals ((int) h.events.size(), 0, "primary @ToAssistant with an empty required Input: no event");
            expectEquals (fmHint (h.at ("fc")), juce::String ("This field is required"), "the error replaces the hint");

            if (auto* ed = fmEditor (h.at ("email")))
                fmType (h, *ed, "a@b.co");

            expectEquals (fmHint (h.at ("fc")), juce::String ("We never share it"), "typing clears the error");
            fmClick (h, h.at ("root/buttons/buttons/0"));
            expectEquals ((int) h.events.size(), 1, "valid: the event is sent");

            if (h.events.size() == 1)
                expectEquals (fmField (h.events[0].formState, "contact", "email")["value"].toString(), juce::String ("a@b.co"));
        }

        beginTest ("m3-rulings.md Ruling 1, real Form: a secondary @ToAssistant sends without validating; a primary @Set runs");
        {
            FmHarness h;
            h.load ("$x = 0\n"
                    "root = Form(\"f\", Buttons([Button(\"Later\", @ToAssistant(\"later\"), \"secondary\"), Button(\"Bump\", @Set($x, 5))]), [fc])\n"
                    "fc = FormControl(\"Name\", Input(\"name\", \"\", \"text\", {required: true}))\n");
            fmClick (h, h.at ("root/buttons/buttons/0"));
            expectEquals ((int) h.events.size(), 1, "secondary sends");
            expectEquals (fmHint (h.at ("fc")), juce::String(), "and validates nothing");
            fmClick (h, h.at ("root/buttons/buttons/1"));
            expectEquals ((double) h.state ("$x"), 5.0, "primary @Set runs without validating");
            expectEquals (fmHint (h.at ("fc")), juce::String(), "no error");
        }

        beginTest ("FormControl: label asterisk follows rules.required; the input fills the width below the label");
        {
            FmHarness h;
            h.load (fmContact);
            auto* fc = h.at ("fc");
            auto* input = h.at ("email");
            expect (fc != nullptr && input != nullptr);

            if (fc != nullptr && input != nullptr)
            {
                expect (input->getParentComponent() == fc, "the input is the FormControl's child");
                expectEquals (input->getY(), 24 + 8, "label line box 24, gap space-s 8");
                expectEquals (input->getWidth(), fc->getWidth());
                expectEquals (input->getHeight(), 36, "Input medium: 24 + 2 x 5 padding + 2 border");
                expectEquals (fc->getPreferredHeight (400), 24 + 8 + 36 + 8 + 21, "label, input, hint (body-sm 21)");
                expect (dynamic_cast<render::FormFieldStatus*> (input)->fieldRequired(), "required");
            }
        }

        beginTest ("password type masks the text; number type filters non-numeric keys");
        {
            FmHarness h;
            h.load ("root = Stack([Input(\"p\", \"\", \"password\"), Input(\"n\", \"\", \"number\"), Input(\"t\")])\n");
            auto* pw = fmEditor (h.at ("root/children/0"));
            auto* num = fmEditor (h.at ("root/children/1"));
            auto* text = fmEditor (h.at ("root/children/2"));
            expect (pw != nullptr && num != nullptr && text != nullptr);

            if (pw != nullptr && num != nullptr && text != nullptr)
            {
                expect (pw->getPasswordCharacter() != 0, "masked");
                expect (text->getPasswordCharacter() == 0, "plain text is not masked");
                fmType (h, *num, "12ab-3.5");
                expectEquals (num->getText(), juce::String ("12-3.5"));
                fmType (h, *text, "12ab");
                expectEquals (text->getText(), juce::String ("12ab"));

                h.patch ("root = Stack([Input(\"p\", \"\", \"text\"), Input(\"n\", \"\", \"text\"), Input(\"t\")])\n");
                expect (pw->getPasswordCharacter() == 0, "a type change to text unmasks in place");
                fmType (h, *num, "x");
                expectEquals (num->getText(), juce::String ("12-3.5x"), "and lifts the filter");
            }
        }

        beginTest ("Enter in an Input does nothing (the reference form is a div, not a <form>): no event, no write");
        {
            FmHarness h (true);
            h.load ("root = Form(\"f\", Buttons([Button(\"Send\")]), [FormControl(\"Q\", q)])\nq = Input(\"q\")\n");

            auto* ed = fmEditor (h.at ("q"));
            expect (ed != nullptr);

            if (ed != nullptr)
            {
                ed->grabKeyboardFocus();
                fmType (h, *ed, "hi");
                ed->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
                fmPump();
                h.panel.flushForTesting();
                expectEquals ((int) h.events.size(), 0);
                expectEquals (ed->getText(), juce::String ("hi"));
            }
        }

        beginTest ("TextArea: rows sets the height (rows x 24 + 2 x 8 + 2); it does not grow with content; Enter is a new line");
        {
            FmHarness h;
            h.load ("root = Stack([TextArea(\"a\", \"\", 4), TextArea(\"b\")])\n");
            auto* four = h.at ("root/children/0");
            auto* three = h.at ("root/children/1");
            expect (four != nullptr && three != nullptr);

            if (four != nullptr && three != nullptr)
            {
                expectEquals (four->getPreferredHeight (400), 4 * 24 + 18, "four lines tall");
                expectEquals (four->getHeight(), 4 * 24 + 18);
                expectEquals (three->getPreferredHeight (400), 3 * 24 + 18, "rows defaults to 3");

                if (auto* ed = fmEditor (four))
                {
                    expect (ed->isMultiLine() && ed->getReturnKeyStartsNewLine());
                    fmType (h, *ed, "1\n2\n3\n4\n5\n6\n7\n8");
                    expectEquals (four->getPreferredHeight (400), 4 * 24 + 18, "resize: none, no growth");
                    expectEquals (h.formState ({})["a"]["value"].toString(), juce::String ("1\n2\n3\n4\n5\n6\n7\n8"));
                    expectEquals (h.formState ({})["a"]["componentType"].toString(), juce::String ("textarea"));
                }
            }
        }

        beginTest ("streamingPropKeepsCaret");
        {
            FmHarness h (true);
            h.panel.push ("root = Form(\"f\", Buttons([]), [fc])\nfc = FormControl(\"Name\", nm, \"H\")\nnm = Input(\"name\", \"Y");
            h.panel.flushForTesting();
            auto* control = h.at ("nm");
            auto* ed = fmEditor (control);
            expect (ed != nullptr, "the Input exists mid-stream");

            if (ed != nullptr)
            {
                ed->grabKeyboardFocus();
                fmType (h, *ed, "hello");
                ed->setCaretPosition (2);

                bool steady = true;

                for (auto c : juce::String ("our full name"))
                {
                    h.panel.push (juce::String::charToString (c));
                    h.panel.flushForTesting();
                    fmPump (5);
                    steady = steady && h.at ("nm") == control && ed->getText() == "hello" && ed->getCaretPosition() == 2
                             && ed->hasKeyboardFocus (false);
                }

                expect (steady, "placeholder grows: same control, text, caret and focus after every character");
                expectEquals (ed->getTextToShowWhenEmpty(), juce::String ("Your full name"));

                // A second reply (a new program, same statements): the hint under the focused field grows.
                h.panel.push ("\")\n");
                h.panel.end();
                h.panel.flushForTesting();
                h.panel.push ("root = Form(\"f\", Buttons([]), [fc])\nnm = Input(\"name\", \"Your full name\")\n"
                              "fc = FormControl(\"Name\", nm, \"");
                h.panel.flushForTesting();

                for (auto c : juce::String ("Hint that grows"))
                {
                    h.panel.push (juce::String::charToString (c));
                    h.panel.flushForTesting();
                    fmPump (2);
                    steady = steady && h.at ("nm") == control && ed->getText() == "hello" && ed->getCaretPosition() == 2
                             && ed->hasKeyboardFocus (false);
                }

                h.panel.push ("\")\n");
                h.panel.end();
                h.panel.flushForTesting();
                expectEquals (fmHint (h.at ("fc")), juce::String ("Hint that grows"));
                expect (steady, "hint grows: same control, text, caret and focus");
                expectEquals (fmField (h.formState ("f"), "f", "name")["value"].toString(), juce::String ("hello"));
            }
        }

        beginTest ("typedValueSurvivesDefaultCompleting");
        {
            FmHarness h;
            h.panel.push ("root = Input(\"name\", \"Name\", \"text\", {}, $name)\n$name = \"Ta");
            h.panel.flushForTesting();
            auto* control = h.at ("root");
            auto* ed = fmEditor (control);
            expect (ed != nullptr);

            if (ed != nullptr)
            {
                expectEquals (ed->getText(), juce::String ("Ta"), "the half-written default shows");
                ed->selectAll();
                fmType (h, *ed, "hello");
                expectEquals (h.state ("$name").toString(), juce::String ("hello"));

                h.panel.push ("rik\"\n");
                h.panel.flushForTesting();
                h.panel.end();
                h.panel.flushForTesting();
                expect (h.at ("root") == control, "same control");
                expectEquals (ed->getText(), juce::String ("hello"), "the typed value stays");
                expectEquals (h.state ("$name").toString(), juce::String ("hello"));
            }
        }

        beginTest ("selectItemsChangeKeepsStoredValue");
        {
            FmHarness h;
            h.load ("$c = \"b\"\nroot = Select(\"c\", [SelectItem(\"a\", \"A\"), SelectItem(\"b\", \"B\")], \"Pick one\", {}, $c)\n");
            auto* combo = fmCombo (h.at ("root"));
            expect (combo != nullptr);

            if (combo != nullptr)
            {
                expectEquals (combo->getText(), juce::String ("B"));
                expectEquals (combo->getTextWhenNothingSelected(), juce::String ("Pick one"));

                h.patch ("root = Select(\"c\", [SelectItem(\"a\", \"A\")], \"Pick one\", {}, $c)\n");
                fmPump();
                h.panel.flushForTesting();
                expectEquals (combo->getSelectedId(), 0, "no selection shown");
                expectEquals (combo->getNumItems(), 1);
                expectEquals (h.state ("$c").toString(), juce::String ("b"), "the store keeps its value: no write-back");

                h.patch ("root = Select(\"c\", [SelectItem(\"a\", \"A\"), SelectItem(\"b\", \"B\")], \"Pick one\", {}, $c)\n");
                expectEquals (combo->getText(), juce::String ("B"), "the item returns and shows again");

                combo->setSelectedId (1, juce::sendNotificationSync);   // a person picks "A"
                fmPump();
                h.panel.flushForTesting();
                expectEquals (h.state ("$c").toString(), juce::String ("a"));
            }
        }

        beginTest ("Select: an unbound pick goes to formState as \"select\"; a required Select validates on change");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([Button(\"Go\")]), [fc])\n"
                    "fc = FormControl(\"Size\", s)\n"
                    "s = Select(\"size\", [SelectItem(\"s\", \"Small\"), SelectItem(\"\", \"Dropped\"), SelectItem(\"l\", \"\")], \"\", {required: true})\n");
            auto* combo = fmCombo (h.at ("s"));
            expect (combo != nullptr);

            if (combo != nullptr)
            {
                expectEquals (combo->getNumItems(), 2, "an item with an empty value is dropped (Select/index.tsx:43)");
                expectEquals (combo->getItemText (1), juce::String ("l"), "an empty label shows the value");
                expectEquals (combo->getTextWhenNothingSelected(), juce::String ("Select..."), "the default placeholder");
                fmClick (h, h.at ("root/buttons/buttons/0"));
                expectEquals ((int) h.events.size(), 0);
                expectEquals (fmHint (h.at ("fc")), juce::String ("This field is required"));

                combo->setSelectedId (2, juce::sendNotificationSync);
                fmPump();
                h.panel.flushForTesting();
                expectEquals (fmHint (h.at ("fc")), juce::String(), "the change validates the field: error gone");
                const auto field = fmField (h.formState ("f"), "f", "size");
                expectEquals (field["value"].toString(), juce::String ("l"));
                expectEquals (field["componentType"].toString(), juce::String ("select"));
            }
        }

        beginTest ("Select sizes: small 32, medium (default) 36, large 40");
        {
            FmHarness h;
            h.load ("$v = \"\"\nroot = Stack([Select(\"a\", [], \"\", {}, $v, \"small\"), Select(\"b\", []), Select(\"c\", [], \"\", {}, $v, \"large\")])\n");

            for (auto [address, height] : { std::pair { "root/children/0", 32 }, { "root/children/1", 36 }, { "root/children/2", 40 } })
                if (auto* s = h.at (address))
                    expectEquals (s->getPreferredHeight (400), height, address);
                else
                    expect (false, juce::String ("missing ") + address);
        }

        beginTest ("fieldText: a NaN or infinite number shows as JS text and never reaches juce::var::toString (UB for NaN)");
        {
            expectEquals (render::fieldText (juce::var (std::nan (""))), juce::String ("NaN"));
            expectEquals (render::fieldText (juce::var (HUGE_VAL)), juce::String ("Infinity"));
            expectEquals (render::fieldText (juce::var (-HUGE_VAL)), juce::String ("-Infinity"));
            expectEquals (render::fieldText (juce::var (0.25)), juce::String ("0.25"));
            expectEquals (render::fieldText (juce::var (30)), juce::String ("30"));
            // Behaviour change (fix round 2): a whole-number double (the lexer stores every number as a double) shows
            // as "30", not juce's "30.0", so a Select pick of a numeric option writes "5", not "5.0".
            expectEquals (render::fieldText (juce::var (30.0)), juce::String ("30"));
            expectEquals (render::fieldText (juce::var (1e21)), juce::String ("1e+21"));   // JS String (1e21)
            expectEquals (render::fieldText (juce::var ("hi")), juce::String ("hi"));
        }

        beginTest ("TextArea: rows of NaN, infinity or 1e12 never reach an int cast; NaN and zero give the default 3, huge is capped at 1000");
        {
            FmHarness h;
            h.load ("root = Stack([TextArea(\"a\", \"\", 0/0), TextArea(\"b\", \"\", 1e12), TextArea(\"c\", \"\", -5), TextArea(\"d\", \"\", 2.9)])\n");
            const int expected[] { 3, 1000, 3, 2 };

            for (int i = 0; i < 4; ++i)
                if (auto* a = h.at ("root/children/" + juce::String (i)))
                    expectEquals (a->getPreferredHeight (400), expected[i] * 24 + 18, "rows case " + juce::String (i));
                else
                    expect (false, "missing TextArea " + juce::String (i));
        }
    }
};

static FormTests formTests;
