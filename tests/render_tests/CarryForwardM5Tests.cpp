#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

// Milestone 5, task 0.6 (MOO-948): the review Minors carried out of Milestone 4.

namespace
{
    /** A click on `c`: mouse up inside it, the way a person ends a click. */
    void cfClick (juce::Component& c)
    {
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        const juce::Point<float> at { 10.0f, 10.0f };
        c.mouseUp (juce::MouseEvent (source, at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                     &c, &c, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, false));
    }

    const char* const cfActionItem = "root = ListBlock([a])\na = ListItem(\"Go ahead\", null, null, \"Open\", @ToAssistant(\"the message\"))\n";
}

struct CarryForwardM5Tests : juce::UnitTest
{
    CarryForwardM5Tests() : juce::UnitTest ("Carry forward M5", "render") {}

    void runTest() override
    {
        // m4-carry-forward.md, "Carry to M5": the accessible title ignored a numeric label (it asked isString()).
        beginTest ("numericLabelBecomesAccessibleTitle");
        {
            FmHarness h;
            // A literal number is refused by the schema (label is a string), so the number arrives the one way it can: a bound
            // variable's value, which the reconciler substitutes into the props after validation.
            h.load ("$n = 5\nroot = Button($n)\n");

            if (auto* b = h.at ("root"))
                expectEquals (b->getTitle(), juce::String ("5"), "Button(label: 5) is titled \"5\", not its statement name");
            else
                expect (false, "the Button mounted");

            FmHarness text;
            text.load ("root = Button(\"Volume\")\n");

            if (auto* b = text.at ("root"))
                expectEquals (b->getTitle(), juce::String ("Volume"), "a string label still wins");
        }

        // Button is disabled while a reply streams (ButtonBaseComponent::applyContext); a ListItem with an action follows.
        beginTest ("listItemNotClickableWhileStreaming");
        {
            FmHarness h;
            h.panel.push (cfActionItem);   // no end(): the reply is still streaming
            h.panel.flushForTesting();
            auto* a = h.at ("a");
            expect (a != nullptr, "the item mounted");

            if (a != nullptr)
            {
                cfClick (*a);
                const auto enter = a->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
                fmPump (50);
                expectEquals ((int) h.events.size(), 0, "a click while streaming runs nothing");
                expect (! enter, "Enter while streaming is not taken");
                expect (! a->getWantsKeyboardFocus(), "not focusable while streaming");

                h.panel.end();
                h.panel.flushForTesting();
                cfClick (*a);
                fmPump (50);
                expectEquals ((int) h.events.size(), 1, "after end() the same click runs the action");
                expect (a->getWantsKeyboardFocus(), "focusable again after end()");

                if (h.events.size() == 1)
                    expectEquals (h.events[0].humanFriendlyMessage, juce::String ("the message"));
            }
        }

        // render::afterPass: the one "write after the pass" helper.
        beginTest ("afterPassSkipsDestroyedOwner");
        {
            int ran = 0;
            auto owner = std::make_unique<juce::Component>();
            render::afterPass (*owner, [&ran] { ++ran; });
            owner.reset();   // the owner dies before the pass ends: the write must not run
            fmPump (30);
            expectEquals (ran, 0, "a write queued for an owner that no longer exists is skipped");

            juce::Component live;
            int liveRan = 0;
            render::afterPass (live, [&liveRan] { ++liveRan; });
            expectEquals (liveRan, 0, "not run in the caller's own stack");
            fmPump (30);
            expectEquals (liveRan, 1, "a live owner's write runs once, after the pass");
            fmPump (30);
            expectEquals (liveRan, 1, "and only once");
        }
    }
};

static CarryForwardM5Tests carryForwardM5Tests;
