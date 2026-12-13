#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

// m3-rulings.md Ruling 24 (design 6.12; keeps m3-rulings.md Ruling 23's rule): a person's typing is never lost while the field's own statement is
// still streaming, and nothing is written under a half-written identity. When the statement closes, the held typing carries the typed text into its `$variable` unless a person or an action already wrote that
// variable; a name that settles ("n", "na", "name") carries the text under the final name.

namespace
{
    void carryStream (FmHarness& h, const juce::String& text)
    {
        for (int i = 0; i < text.length(); ++i)
        {
            h.panel.push (text.substring (i, i + 1));
            h.panel.flushForTesting();
        }
    }

    /** Streams `text`; `bad` collects every step at which the field at `address` shows something containing `forbidden`. */
    void carryStreamWatch (FmHarness& h, const juce::String& text, const juce::String& address, const juce::String& forbidden, juce::String& bad)
    {
        for (int i = 0; i < text.length(); ++i)
        {
            h.panel.push (text.substring (i, i + 1));
            h.panel.flushForTesting();

            if (auto* e = fmEditor (h.at (address)); e != nullptr && e->getText().contains (forbidden))
                bad += "[" + text.substring (0, i + 1).getLastCharacters (12) + " -> " + e->getText() + "] ";
        }
    }

    const char* const carryHead = "root = Form(\"f\", Buttons([go]), [nf])\n"
                                  "go = Button(\"Go\", @Set($name, \"y\"))\n"
                                  "$name = \"x\"\n"
                                  "nf = FormControl(\"Name\", ni)\n";
}

struct TypingCarryTests : juce::UnitTest
{
    TypingCarryTests() : juce::UnitTest ("TypingCarry", "render") {}

    void runTest() override
    {
        beginTest ("carry: typing before `$name)` arrives beats the declared default $name = \"x\"");
        {
            FmHarness h (true);
            carryStream (h, juce::String (carryHead) + "ni = Input(\"name\", \"\", \"text\", {}, ");
            auto* editor = fmEditor (h.at ("ni"));
            expect (editor != nullptr);

            if (editor != nullptr)
            {
                editor->grabKeyboardFocus();
                fmType (h, *editor, "typed");
                expectEquals (editor->getText(), juce::String ("typed"));
                const juce::String rest ("$name)\n");

                for (int i = 0; i < rest.length(); ++i)
                {
                    h.panel.push (rest.substring (i, i + 1));
                    h.panel.flushForTesting();
                    expectEquals (fmEditor (h.at ("ni"))->getText(), juce::String ("typed"), "text at \"" + rest.substring (0, i + 1) + "\"");
                    expect (fmEditor (h.at ("ni"))->hasKeyboardFocus (false), "focus kept");
                }

                h.panel.end();
                h.panel.flushForTesting();
                h.panel.flushForTesting();   // the pass that queued the carry dirtied the panel; this one shows the variable
                expectEquals (fmEditor (h.at ("ni"))->getText(), juce::String ("typed"));
                expectEquals (h.state ("$name").toString(), juce::String ("typed"), "the variable carries the typing");
                expectEquals (fmField (h.formState ("f"), "f", "name")["value"].toString(), juce::String ("typed"));
            }
        }

        beginTest ("carry: a variable an action wrote (@Set) wins over the typing");
        {
            FmHarness h (true);
            carryStream (h, juce::String (carryHead) + "ni = Input(\"name\", \"\", \"text\", {}, ");
            h.panel.end();   // actions run on a finished program
            h.panel.flushForTesting();   // the pass that tells the Button the stream ended; without it a vblank pass races the click
            fmClick (h, h.at ("go"));
            expectEquals (h.state ("$name").toString(), juce::String ("y"), "the action wrote it");
            auto* editor = fmEditor (h.at ("ni"));
            expect (editor != nullptr);

            if (editor != nullptr)
            {
                fmType (h, *editor, "typed");
                h.patch ("ni = Input(\"name\", \"\", \"text\", {}, $name)\n");
                expectEquals (h.state ("$name").toString(), juce::String ("y"), "the variable keeps what the action wrote");
                expectEquals (fmEditor (h.at ("ni"))->getText(), juce::String ("y"), "the field shows the variable");
            }
        }

        beginTest ("carry: a name that settles (n, na, name) keeps the text, and no half-name field is left behind");
        {
            FmHarness h (true);
            carryStream (h, juce::String (carryHead) + "ni = Input(\"n");
            auto* editor = fmEditor (h.at ("ni"));
            expect (editor != nullptr);

            if (editor != nullptr)
            {
                editor->grabKeyboardFocus();
                fmType (h, *editor, "typed");
                const juce::String rest ("ame\", \"\", \"text\", {}, $name)\n");

                for (int i = 0; i < rest.length(); ++i)
                {
                    h.panel.push (rest.substring (i, i + 1));
                    h.panel.flushForTesting();
                    expectEquals (fmEditor (h.at ("ni"))->getText(), juce::String ("typed"), "text at \"" + rest.substring (0, i + 1) + "\"");
                }

                h.panel.end();
                h.panel.flushForTesting();
                h.panel.flushForTesting();
                expectEquals (h.state ("$name").toString(), juce::String ("typed"));
                const auto form = h.formState ("f")["f"];
                expect (form.getDynamicObject() != nullptr && form.getDynamicObject()->getProperties().size() == 1, "one field");
                expect (form.getDynamicObject() != nullptr && form["name"].getDynamicObject() != nullptr, "the field is called name");
            }
        }

        beginTest ("round 2 (i): a declared prefix variable ($email) is never written while $emailConfirm streams");
        {
            FmHarness h (true);
            carryStream (h, "root = Form(\"f\", Buttons([]), [nf])\n$email = \"\"\n$emailConfirm = \"c0\"\n"
                            "nf = FormControl(\"E\", ni)\nni = Input(\"email\", \"\", \"text\", {}, $email");
            auto* editor = fmEditor (h.at ("ni"));
            expect (editor != nullptr);

            if (editor != nullptr)
            {
                fmType (h, *editor, "typed");
                expectEquals (h.state ("$email").toString(), juce::String(), "nothing is written while the statement is open");
                expect (! h.panel.runtime().store().isTouched ("$email"), "$email is untouched");
                carryStream (h, "Confirm)\n");
                h.panel.end();
                h.panel.flushForTesting();
                h.panel.flushForTesting();
                expectEquals (h.state ("$email").toString(), juce::String());
                expect (! h.panel.runtime().store().isTouched ("$email"));
                expectEquals (h.state ("$emailConfirm").toString(), juce::String ("typed"));
                expectEquals (fmEditor (h.at ("ni"))->getText(), juce::String ("typed"));
            }
        }

        beginTest ("round 2 (ii): a streamed rebind of a typed field shows the new variable's value, not the old one's");
        {
            FmHarness h (true);
            h.load ("root = Form(\"f\", Buttons([]), [nf])\n$a = \"A\"\nnf = FormControl(\"N\", nm)\n"
                    "nm = Input(\"nm\", \"\", \"text\", {}, $a)\n");
            auto* editor = fmEditor (h.at ("nm"));
            expect (editor != nullptr);

            if (editor != nullptr)
            {
                fmType (h, *editor, "x");
                expectEquals (h.state ("$a").toString(), juce::String ("Ax"));
                h.panel.beginPatch();
                const juce::String patch ("nm = Input(\"nm\", \"\", \"text\", {}, $b)\n$b = \"B\"\n");

                for (int i = 0; i < patch.length(); ++i)
                {
                    h.panel.pushPatch (patch.substring (i, i + 1));
                    h.panel.flushForTesting();
                }

                h.panel.endPatch();
                h.panel.flushForTesting();
                h.panel.flushForTesting();
                expectEquals (h.state ("$b").toString(), juce::String ("B"), "$b keeps its declared value");
                expectEquals (fmEditor (h.at ("nm"))->getText(), juce::String ("B"), "the field shows $b");
                expectEquals (h.state ("$a").toString(), juce::String ("Ax"));
            }
        }

        beginTest ("round 2 (iii): a typed field streaming toward address2 never touches the live sibling `address`");
        {
            FmHarness h (true);
            carryStream (h, "root = Form(\"f\", Buttons([]), [fa, fb])\nfa = FormControl(\"A\", ia)\nia = Input(\"address\", \"\", \"text\", {})\n"
                            "fb = FormControl(\"B\", ib)\n");
            auto* sibling = fmEditor (h.at ("ia"));
            expect (sibling != nullptr);

            if (sibling != nullptr)
            {
                fmType (h, *sibling, "sibling");
                carryStream (h, "ib = Input(\"addres");
                auto* editor = fmEditor (h.at ("ib"));
                expect (editor != nullptr);

                if (editor != nullptr)
                {
                    fmType (h, *editor, "typed");
                    const juce::String rest ("s2\", \"\", \"text\", {})\n");

                    for (int i = 0; i < rest.length(); ++i)
                    {
                        h.panel.push (rest.substring (i, i + 1));
                        h.panel.flushForTesting();
                        expectEquals (fmField (h.formState ("f"), "f", "address")["value"].toString(), juce::String ("sibling"),
                                      "the sibling's value at \"" + rest.substring (0, i + 1) + "\"");
                    }

                    h.panel.end();
                    h.panel.flushForTesting();
                    expectEquals (fmField (h.formState ("f"), "f", "address")["value"].toString(), juce::String ("sibling"));
                    expectEquals (fmField (h.formState ("f"), "f", "address2")["value"].toString(), juce::String ("typed"), "and the typing lands under its final name");
                }
            }
        }

        beginTest ("round 2: typing while `$n` and then `$na` is half-written writes no stray variable and leaves the declared $n alone");
        {
            FmHarness h (true);
            juce::String sawPre;
            carryStreamWatch (h, "root = Form(\"f\", Buttons([]), [nf])\n$n = \"pre\"\n$name = \"\"\nnf = FormControl(\"N\", ni)\n"
                                 "ni = Input(\"name\", \"\", \"text\", {}, $n", "ni", "pre", sawPre);
            auto* editor = fmEditor (h.at ("ni"));
            expect (editor != nullptr);

            if (editor != nullptr)
            {
                fmType (h, *editor, "A");
                expect (! h.panel.runtime().store().isTouched ("$n"), "typing at the `$n` moment did not touch the declared $n");
                carryStreamWatch (h, "a", "ni", "pre", sawPre);
                fmType (h, *fmEditor (h.at ("ni")), "B");
                expect (h.state ("$na").isVoid(), "no $na was written");
                expect (! h.panel.runtime().store().isTouched ("$n") && ! h.panel.runtime().store().isTouched ("$na"));
                carryStreamWatch (h, "me)\n", "ni", "pre", sawPre);
                h.panel.end();
                h.panel.flushForTesting();
                h.panel.flushForTesting();
                expectEquals (sawPre, juce::String(), "the field never showed $n's value");
                expectEquals (h.state ("$name").toString(), juce::String ("AB"));
                expect (h.state ("$na").isVoid());
                expectEquals (h.state ("$n").toString(), juce::String ("pre"));
            }
        }

        beginTest ("round 3: a field inside an open list statement is held, though the Form that holds the list is closed");
        {
            FmHarness h (true);
            carryStream (h, "root = Form(\"f\", Buttons([]), fields)\n$n = \"pre\"\n$name = \"\"\n"
                            "fields = [Input(\"name\", \"\", \"text\", {}, $na");
            auto* editor = fmEditor (h.at ("root"));
            expect (editor != nullptr);

            if (editor != nullptr)
            {
                fmType (h, *editor, "typed");
                expect (h.state ("$na").isVoid(), "no stray $na");
                expect (! h.panel.runtime().store().isTouched ("$n"), "$n untouched");
                carryStream (h, "me)]\n");
                h.panel.end();
                h.panel.flushForTesting();
                h.panel.flushForTesting();
                expectEquals (h.state ("$name").toString(), juce::String ("typed"));
                expectEquals (h.state ("$n").toString(), juce::String ("pre"));
                expect (h.state ("$na").isVoid());
            }
        }

        beginTest ("round 3: a closed list statement referenced from an open tail is not held");
        {
            FmHarness h (true);
            carryStream (h, "$name = \"\"\nfields = [Input(\"name\", \"\", \"text\", {}, $name)]\nroot = Form(\"f\", Buttons([]), fields");
            auto* editor = fmEditor (h.at ("root"));
            expect (editor != nullptr);

            if (editor != nullptr)
            {
                fmType (h, *editor, "typed");
                expectEquals (h.state ("$name").toString(), juce::String ("typed"), "the typing reaches the store at once");
            }
        }

        beginTest ("round 3: a closed unbound field writes its own entry, not the half-bound variable of an open field with the same name");
        {
            FmHarness h (true);
            carryStream (h, "root = Form(\"f\", Buttons([]), [fa, fb])\nfa = FormControl(\"A\", ia)\nia = Input(\"name\", \"\", \"text\", {})\n"
                            "fb = FormControl(\"B\", ib)\nib = Input(\"name\", \"\", \"text\", {}, $na");
            auto* editor = fmEditor (h.at ("ia"));
            expect (editor != nullptr);

            if (editor != nullptr)
            {
                fmType (h, *editor, "typed");
                expect (h.state ("$na").isVoid(), "no stray $na from the closed field's typing");
                expectEquals (fmField (h.formState ("f"), "f", "name")["value"].toString(), juce::String ("typed"));
            }
        }

        beginTest ("round 3 (24a): a streaming field never shows the live sibling's value, whatever name it passes through");
        {
            FmHarness h (true);
            carryStream (h, "root = Form(\"f\", Buttons([]), [fa, fb])\nfa = FormControl(\"A\", ia)\nia = Input(\"address\", \"\", \"text\", {})\n"
                            "fb = FormControl(\"B\", ib)\n");
            fmType (h, *fmEditor (h.at ("ia")), "sibling");
            juce::String bad;
            carryStreamWatch (h, "ib = Input(\"address", "ib", "sibling", bad);
            carryStreamWatch (h, "2\", \"\", \"text\", {})\n", "ib", "sibling", bad);
            expectEquals (bad, juce::String(), "never showed the sibling's value");
            expectEquals (fmEditor (h.at ("ib"))->getText(), juce::String());
        }

        beginTest ("round 3 (24a): an untyped bound field shows its declared $name = \"x\" once its statement closes");
        {
            FmHarness h (true);
            carryStream (h, "root = Form(\"f\", Buttons([]), [nf])\n$name = \"x\"\nnf = FormControl(\"N\", ni)\n"
                            "ni = Input(\"name\", \"\", \"text\", {}, $name)\n");
            h.panel.flushForTesting();
            expectEquals (fmEditor (h.at ("ni"))->getText(), juce::String ("x"));
        }
    }
};

static TypingCarryTests typingCarryTests;
