#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

// Task 9 carries: blur timing, focus across a move, rebinding, unregistering, a rebuild reading back.

struct FormCarryTests : juce::UnitTest
{
    FormCarryTests() : juce::UnitTest ("Forms: carries", "render") {}

    void runTest() override
    {
        beginTest ("blur validates a field with rules (Input/index.tsx:51-55); focus clears its error (line 43)");
        {
            FmHarness h (true);
            h.load ("root = Form(\"f\", Buttons([]), [fa, fb])\n"
                    "fa = FormControl(\"A\", a)\nfb = FormControl(\"B\", b)\n"
                    "a = Input(\"a\", \"\", \"text\", {required: true})\nb = Input(\"b\")\n");
            auto* ea = fmEditor (h.at ("a"));
            auto* eb = fmEditor (h.at ("b"));
            expect (ea != nullptr && eb != nullptr);

            if (ea != nullptr && eb != nullptr)
            {
                ea->grabKeyboardFocus();
                fmPump();
                expectEquals (fmHint (h.at ("fa")), juce::String(), "no error before the blur");
                eb->grabKeyboardFocus();
                fmPump();
                expectEquals (fmHint (h.at ("fa")), juce::String ("This field is required"), "the blur shows the error");
                eb->grabKeyboardFocus();
                ea->grabKeyboardFocus();
                fmPump();
                expectEquals (fmHint (h.at ("fa")), juce::String(), "focus clears it");
                eb->grabKeyboardFocus();
                fmPump();
                expectEquals (fmHint (h.at ("fb")), juce::String(), "a field with no rules never shows one");
            }
        }

        beginTest ("CARRY focus: a move between parents keeps focus, caret and text, and fires no blur validation");
        {
            FmHarness h (true);
            h.load ("root = Form(\"f\", Buttons([Button(\"Send\")]), [fa])\n"
                    "fa = FormControl(\"A\", nm)\n"
                    "nm = Input(\"name\", \"\", \"text\", {required: true, minLength: 9})\n");
            auto* control = h.at ("nm");
            auto* ed = fmEditor (control);
            expect (ed != nullptr);

            if (ed != nullptr)
            {
                ed->grabKeyboardFocus();
                fmType (h, *ed, "abc");
                ed->setCaretPosition (1);

                h.patch ("root = Form(\"f\", Buttons([Button(\"Send\")]), [fa, fb])\n"
                         "fa = FormControl(\"A\", Input(\"other\"))\nfb = FormControl(\"B\", nm)\n");
                fmPump();
                h.panel.flushForTesting();
                expect (h.at ("nm") == control, "the same control");
                expect (control->getParentComponent() == h.at ("fb"), "now under fb");
                expect (ed->hasKeyboardFocus (false), "focus is back");
                expectEquals (ed->getCaretPosition(), 1);
                expectEquals (ed->getText(), juce::String ("abc"));
                expectEquals (fmHint (h.at ("fb")), juce::String(), "the move fired no blur validation");

                fmClick (h, h.at ("root/buttons/buttons/0"));   // the click does not take focus (triggerClick)
                const auto shown = fmHint (h.at ("fb"));
                expectEquals (shown, juce::String ("Must be at least 9 characters"), "submit shows the error");
                ed->grabKeyboardFocus();

                h.patch ("root = Form(\"f\", Buttons([Button(\"Send\")]), [fb, fa])\n"
                         "fa = FormControl(\"A\", nm)\nfb = FormControl(\"B\", Input(\"other\"))\n");
                fmPump();
                h.panel.flushForTesting();
                expect (control->getParentComponent() == h.at ("fa"), "moved back under fa");
                expect (ed->hasKeyboardFocus (false), "focus is back again");
                expectEquals (fmHint (h.at ("fa")), shown, "the restored focus does not clear the error");
            }
        }

        beginTest ("CARRY rebinding: rebind $a -> $b, unbind, and move to another form: formState never reads a stale var");
        {
            FmHarness h;
            h.load ("$a = \"\"\n$b = \"B\"\n"
                    "root = Stack([f, g])\n"
                    "f = Form(\"f\", Buttons([]), [fc])\ng = Form(\"g\", Buttons([]), [])\n"
                    "fc = FormControl(\"Name\", nm)\n"
                    "nm = Input(\"name\", \"\", \"text\", {}, $a)\n");
            auto* ed = fmEditor (h.at ("nm"));
            expect (ed != nullptr);

            if (ed != nullptr)
            {
                fmType (h, *ed, "x");
                expectEquals (fmField (h.formState ("f"), "f", "name")["value"].toString(), juce::String ("x"), "reads $a");

                h.patch ("nm = Input(\"name\", \"\", \"text\", {}, $b)\n");
                expectEquals (ed->getText(), juce::String ("B"), "shows $b");
                expectEquals (fmField (h.formState ("f"), "f", "name")["value"].toString(), juce::String ("B"), "rebind: reads $b");
                expectEquals (h.state ("$a").toString(), juce::String ("x"), "$a untouched");
                fmType (h, *ed, "!");
                expectEquals (h.state ("$b").toString(), juce::String ("B!"), "typing now writes $b");
                expectEquals (h.state ("$a").toString(), juce::String ("x"));

                h.patch ("nm = Input(\"name\")\n");
                expectEquals (ed->getText(), juce::String ("B!"), "unbound: keeps what it shows");
                h.panel.setState ("$b", "changed");
                h.panel.flushForTesting();
                expectEquals (fmField (h.formState ("f"), "f", "name")["value"].toString(), juce::String ("B!"), "unbind: a plain field");
                expectEquals (ed->getText(), juce::String ("B!"), "and no longer follows $b");

                h.patch ("f = Form(\"f\", Buttons([]), [])\ng = Form(\"g\", Buttons([]), [fc])\n");
                const auto moved = fmField (h.formState ("g"), "g", "name");
                expectEquals (moved["value"].toString(), juce::String ("B!"), "moved: registered in g");
                expectEquals (moved["componentType"].toString(), juce::String ("input"));
                expectEquals (ed->getText(), juce::String ("B!"));
            }
        }

        beginTest ("CARRY rebinding: a field moved to another form while bound reads its var there");
        {
            FmHarness h;
            h.load ("$a = \"\"\nroot = Stack([f, g])\n"
                    "f = Form(\"f\", Buttons([]), [fc])\ng = Form(\"g\", Buttons([]), [])\n"
                    "fc = FormControl(\"Name\", Input(\"name\", \"\", \"text\", {}, $a))\n");

            if (auto* ed = fmEditor (h.at ("fc")))
                fmType (h, *ed, "q");

            h.patch ("f = Form(\"f\", Buttons([]), [])\ng = Form(\"g\", Buttons([]), [fc])\n");
            h.panel.setState ("$a", "later");
            h.panel.flushForTesting();
            expectEquals (fmField (h.formState ("g"), "g", "name")["value"].toString(), juce::String ("later"));
        }

        beginTest ("a destroyed field and a field that left its form are unregistered: submit passes, nothing dangles");
        {
            FmHarness h;
            h.load ("root = Stack([f, out])\nout = Stack([])\n"
                    "f = Form(\"f\", Buttons([Button(\"Send\", @ToAssistant(\"go\"))]), [FormControl(\"A\", a), FormControl(\"B\", b)])\n"
                    "a = Input(\"a\", \"\", \"text\", {required: true})\nb = Input(\"b\", \"\", \"text\", {required: true})\n");
            fmClick (h, h.at ("f/buttons/buttons/0"));
            expectEquals ((int) h.events.size(), 0, "both required fields block the submit");

            h.patch ("f = Form(\"f\", Buttons([Button(\"Send\", @ToAssistant(\"go\"))]), [FormControl(\"B\", b)])\nout = Stack([a])\n");
            expect (h.at ("a") != nullptr, "a lives on outside the form");
            h.patch ("f = Form(\"f\", Buttons([Button(\"Send\", @ToAssistant(\"go\"))]), [])\n");
            expect (h.at ("b") == nullptr, "b is destroyed");
            fmClick (h, h.at ("f/buttons/buttons/0"));
            expectEquals ((int) h.events.size(), 1, "neither the moved nor the destroyed field is validated");
        }

        beginTest ("rules removed: the field leaves validation ({required: false} is no rule)");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([Button(\"Send\")]), [FormControl(\"A\", a)])\na = Input(\"a\", \"\", \"text\", {required: true})\n");
            h.patch ("a = Input(\"a\", \"\", \"text\", {required: false})\n");
            fmClick (h, h.at ("root/buttons/buttons/0"));
            expectEquals ((int) h.events.size(), 1, "{required: false} is no rule (parseStructuredRules skips false)");
        }

        beginTest ("a control rebuilt after a type change reads its value back from the store (design 6.7)");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [FormControl(\"Notes\", n)])\nn = Input(\"notes\")\n");

            if (auto* ed = fmEditor (h.at ("n")))
                fmType (h, *ed, "abc");

            h.patch ("n = TextArea(\"notes\")\n");
            expectEquals (h.panel.reconciler().typeOf ("n"), juce::String ("TextArea"));
            auto* rebuilt = fmEditor (h.at ("n"));
            expect (rebuilt != nullptr && rebuilt->getText() == "abc", "the TextArea shows the stored value");
        }

        beginTest ("m3-rulings.md Ruling 10: nothing registers while streaming; the end registers; a new stream unregisters");
        {
            const juce::String program = "root = Form(\"f\", Buttons([]), [FormControl(\"A\", a)])\n"
                                         "a = Input(\"a\", \"\", \"text\", {required: true})\n";
            FmHarness h;
            h.panel.push (program);
            h.panel.flushForTesting();
            render::RenderContext group;

            if (auto* form = h.at ("root"))
                form->adjustChildContext (group);

            expect (group.validation != nullptr, "the Form gives its subtree a validation group");

            if (group.validation != nullptr)
            {
                expect (group.validation->validateForm(), "mid-stream: the empty required field is not registered");
                h.panel.end();
                h.panel.flushForTesting();
                expect (! group.validation->validateForm(), "the stream ended: it is registered and blocks");
                h.panel.push (program);   // a new reply, same statements
                h.panel.flushForTesting();
                expect (group.validation->validateForm(), "a new stream unregisters it");
                h.panel.end();
                h.panel.flushForTesting();
                expect (! group.validation->validateForm(), "and its end registers it again");
            }
        }

        beginTest ("race: an edit not yet in the store survives a pass that shows another value, then is written");
        {
            FmHarness h;
            h.load ("$name = \"\"\nroot = Input(\"name\", \"\", \"text\", {}, $name)\n");
            auto* ed = fmEditor (h.at ("root"));
            expect (ed != nullptr);

            if (ed != nullptr)
            {
                ed->insertTextAtCaret ("x");   // onTextChange is posted, not run
                h.panel.setState ("$name", "other");
                h.panel.flushForTesting();
                expectEquals (ed->getText(), juce::String ("x"), "the pass does not undo the typing");
                fmPump();
                h.panel.flushForTesting();
                expectEquals (h.state ("$name").toString(), juce::String ("x"), "the typing reaches the store");
            }
        }

        beginTest ("race: a Select pick still on its way (async onChange) survives an items change");
        {
            FmHarness h;
            h.load ("$c = \"a\"\nroot = Select(\"c\", [SelectItem(\"a\", \"A\"), SelectItem(\"b\", \"B\")], \"\", {}, $c)\n");
            auto* combo = fmCombo (h.at ("root"));
            expect (combo != nullptr);

            if (combo != nullptr)
            {
                combo->setSelectedId (2);   // a person picks "B"; the default notification is async
                h.patch ("root = Select(\"c\", [SelectItem(\"x\", \"X\"), SelectItem(\"a\", \"A\"), SelectItem(\"b\", \"B\")], \"\", {}, $c)\n");
                fmPump();
                h.panel.flushForTesting();
                expectEquals (h.state ("$c").toString(), juce::String ("b"), "the pick is written");
                expectEquals (combo->getText(), juce::String ("B"), "and shown");
            }
        }

        beginTest ("race: a Select pick still on its way survives the end-of-stream pass");
        {
            FmHarness h;
            h.panel.push ("$c = \"a\"\nroot = Select(\"c\", [SelectItem(\"a\", \"A\"), SelectItem(\"b\", \"B\")], \"\", {}, $c)\n");
            h.panel.flushForTesting();
            auto* combo = fmCombo (h.at ("root"));
            expect (combo != nullptr);

            if (combo != nullptr)
            {
                combo->setSelectedId (2);
                h.panel.end();
                h.panel.flushForTesting();   // the context change re-runs update before onChange
                fmPump();
                h.panel.flushForTesting();
                expectEquals (h.state ("$c").toString(), juce::String ("b"), "the pick is written");
                expectEquals (combo->getText(), juce::String ("B"));
            }
        }

        beginTest ("same-name fields: when the newer one goes, the older one is validated again");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([Button(\"Send\", @ToAssistant(\"go\"))]), [fa, FormControl(\"B\", b)])\n"
                    "fa = FormControl(\"A\", a)\n"
                    "a = Input(\"n\", \"\", \"text\", {required: true})\nb = Input(\"n\", \"\", \"text\", {required: true})\n");
            h.patch ("root = Form(\"f\", Buttons([Button(\"Send\", @ToAssistant(\"go\"))]), [fa])\n");
            expect (h.at ("b") == nullptr, "the second field is destroyed");
            fmClick (h, h.at ("root/buttons/buttons/0"));
            expectEquals ((int) h.events.size(), 0, "the empty required survivor blocks the submit");
            expectEquals (fmHint (h.at ("fa")), juce::String ("This field is required"), "with its error");
        }

        beginTest ("a control rebuilt after a type change keeps its store entry through a move to another form");
        {
            FmHarness h;
            h.load ("root = Stack([f, g])\nf = Form(\"f\", Buttons([]), [fc])\ng = Form(\"g\", Buttons([]), [])\n"
                    "fc = FormControl(\"Notes\", n)\nn = Input(\"notes\")\n");

            if (auto* ed = fmEditor (h.at ("n")))
                fmType (h, *ed, "abc");

            h.patch ("n = TextArea(\"notes\")\n");
            h.patch ("f = Form(\"f\", Buttons([]), [])\ng = Form(\"g\", Buttons([]), [fc])\n");
            expectEquals (fmField (h.formState ("g"), "g", "notes")["value"].toString(), juce::String ("abc"), "the value travels");
            auto* rebuilt = fmEditor (h.at ("n"));
            expect (rebuilt != nullptr && rebuilt->getText() == "abc", "and is still shown");
        }
    }
};

static FormCarryTests formCarryTests;
