#include "FormTestHarness.h"
#include "GalleryCatalog.h"

#include <iostream>

using namespace openui;
using namespace openui::formtest;

// Window: a plain desktop juce::Component (showing, with a peer, so keyboard focus is real), not a
// DocumentWindow. In the sample program `status` sits beside the Form in `root`, so the 1,000 patches
// change a sibling of the form, never the form itself.
// Task 11, design 6.12: a streamed form stays the same form. Phase 1 streams the sample form one
// character at a time and types into it; phase 2 patches an unrelated statement 1,000 times.
// After every step every control that existed before is the same object and keeps what the person gave it.

namespace
{
    struct StillnessWatch
    {
        std::map<juce::String, render::RenderedComponent*> seen;
        int steps = 0, failures = 0;
        bool typed = false, slid = false, emailTyped = false;

        /** One step's checks; returns the first thing that is wrong ("" when all is well). */
        juce::String check (FmHarness& h)
        {
            ++steps;
            juce::String problem;

            for (const auto& [address, pointer] : seen)
                if (h.at (address) != pointer)
                    problem = problem.isEmpty() ? "the control at \"" + address + "\" changed or went" : problem;

            for (const auto& address : h.panel.reconciler().addresses())
                seen.emplace (address, h.at (address));

            if (emailTyped)
            {
                auto* email = fmEditor (h.at ("emailInput"));

                if (email == nullptr || email->getText() != "world")
                    problem = problem.isEmpty() ? "the email Input lost its text" : problem;
                else if (email->getCaretPosition() != 2)
                    problem = problem.isEmpty() ? "the email Input's caret moved" : problem;
            }

            if (typed)
            {
                auto* editor = fmEditor (h.at ("nameInput"));

                if (editor == nullptr || ! editor->hasKeyboardFocus (false))
                    problem = problem.isEmpty() ? "the Input lost keyboard focus" : problem;
                else if (editor->getCaretPosition() != 3 || editor->getText() != "hello")
                    problem = problem.isEmpty() ? "caret " + juce::String (editor->getCaretPosition()) + " text \"" + editor->getText() + "\"" : problem;
            }

            if (slid)
            {
                auto* slider = fmFind<juce::Slider> (h.at ("volume"));

                if (slider == nullptr || ! juce::approximatelyEqual (slider->getValue(), 42.0))
                    problem = problem.isEmpty() ? "the Slider is not at 42" : problem;
            }

            failures += problem.isEmpty() ? 0 : 1;
            return problem;
        }
    };
}

struct StillnessTests : juce::UnitTest
{
    StillnessTests() : juce::UnitTest ("Stillness", "render") {}

    void runTest() override
    {
        beginTest ("stillness: a streamed form keeps focus, caret, text and slider through the stream and 1,000 re-reads");
        {
            FmHarness h (true);
            expect (h.window.isShowing() && h.panel.isShowing(), "the window is really showing");
            StillnessWatch watch;
            juce::String firstProblem;
            const juce::String program (gallery::sampleFormProgram());

            for (int i = 0; i < program.length(); ++i)
            {
                h.panel.push (program.substring (i, i + 1));
                h.panel.flushForTesting();

                // Two people-moments (design 6.12, R10). The unbound email Input is typed into the moment its field name is
                // written, and the bound name Input the moment the reconciler has it: both while their own statements, names,
                // bindings and rules still stream in (m3-rulings.md Ruling 24: typing is never lost; a binding that arrives later carries
                // it into `$name`). The Slider is used once its statement is complete.
                const auto written = program.substring (0, i + 1);

                if (auto* email = fmEditor (h.at ("emailInput")); ! watch.emailTyped && email != nullptr && written.contains ("Input(\"email\","))
                {
                    email->insertTextAtCaret ("world");
                    email->setCaretPosition (2);
                    fmPump();
                    h.panel.flushForTesting();
                    watch.emailTyped = true;
                }

                auto* editor = fmEditor (h.at ("nameInput"));

                if (! watch.typed && editor != nullptr)   // the moment the reconciler has it: its name, binding and rules still stream in
                {
                    editor->grabKeyboardFocus();
                    expect (editor->hasKeyboardFocus (false), "the Input took focus");
                    editor->insertTextAtCaret ("hello");
                    editor->setCaretPosition (3);
                    fmPump();
                    h.panel.flushForTesting();
                    watch.typed = true;
                }

                if (watch.typed && ! watch.slid && written.contains ("{}, $volume)\n"))
                    if (auto* slider = fmFind<juce::Slider> (h.at ("volume")))
                    {
                        slider->onDragStart();
                        slider->setValue (42.0, juce::sendNotificationSync);
                        slider->onDragEnd();
                        fmPump();
                        h.panel.flushForTesting();
                        watch.slid = true;
                    }

                const auto p = watch.check (h);
                firstProblem = firstProblem.isEmpty() ? (p.isEmpty() ? p : "stream char " + juce::String (i) + ": " + p) : firstProblem;
            }

            h.panel.end();
            h.panel.flushForTesting();
            expect (watch.emailTyped && watch.typed && watch.slid, "the Input and Slider appeared during the stream, so the person used them mid-stream");
            const auto streamProblem = watch.check (h);
            firstProblem = firstProblem.isEmpty() ? streamProblem : firstProblem;

            expectEquals (juce::String (h.state ("$name").toString()), juce::String ("hello"), "the store got the typed text");
            expectEquals ((double) h.state ("$volume")[0], 42.0, "the store got the slider value");

            double reread = 0;   // only the patch and its flush, not the checks

            for (int i = 0; i < 1000; ++i)
            {
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                // The sibling `status` AND the focused field's own non-identity prop (its placeholder), so Input::update
                // runs on the focused control on every re-read and focus, caret and text are checked through it.
                h.patch ("status = TextContent(\"tick " + juce::String (i) + "\")\n"
                         "nameInput = Input(\"name\", \"Your name " + juce::String (i) + "\", \"text\", {required: true}, $name)\n");
                reread += juce::Time::getMillisecondCounterHiRes() - t0;
                const auto p = watch.check (h);
                firstProblem = firstProblem.isEmpty() && p.isNotEmpty() ? "re-read " + juce::String (i) + ": " + p : firstProblem;
            }

            const auto mean = reread / 1000.0;
            expectEquals (firstProblem, juce::String(), "no step moved, rebuilt or reset anything");
            expectEquals (watch.failures, 0);
            expectEquals (fmEditor (h.at ("nameInput"))->getText(), juce::String ("hello"));
            expectEquals (fmEditor (h.at ("nameInput"))->getTextToShowWhenEmpty(), juce::String ("Your name 999"), "the focused Input was updated on every re-read");
            std::cout << "stillness: " << watch.steps << " steps, " << watch.failures << " failures, mean re-read "
                      << juce::String (mean, 3) << " ms" << std::endl;
        }

        beginTest ("tabOrderFollowsTree: Tab from the bound Input lands on the email Input");
        {
            FmHarness h (true);
            h.load (gallery::sampleFormProgram());
            auto* name = fmEditor (h.at ("nameInput"));
            auto* email = fmEditor (h.at ("emailInput"));
            expect (name != nullptr && email != nullptr);

            if (name != nullptr && email != nullptr && h.window.getPeer() != nullptr)
            {
                name->grabKeyboardFocus();
                expect (name->hasKeyboardFocus (false));
                h.window.getPeer()->handleKeyPress (juce::KeyPress (juce::KeyPress::tabKey));
                expect (email->hasKeyboardFocus (false), "Tab moved to the email Input");
                h.window.getPeer()->handleKeyPress (juce::KeyPress (juce::KeyPress::tabKey, juce::ModifierKeys::shiftModifier, 0));
                expect (name->hasKeyboardFocus (false), "Shift-Tab came back");
            }
        }
    }
};

static StillnessTests stillnessTests;
