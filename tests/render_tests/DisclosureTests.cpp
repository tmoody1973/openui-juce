#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

// Milestone 4, task 7: Tabs, TabItem, Accordion, AccordionItem. Reference behaviour:
// docs/plans/research/m4-reference-behaviour.md sections 12 and 13.

namespace
{
    const char* const dcTabsHead = "root = Stack([tabs])\n"
                                   "tabs = Tabs([tabA, tabB, tabC])\n";
    const char* const dcTabA = "tabA = TabItem(\"a\", \"Alpha\", [ta])\nta = TextContent(\"First tab body\")\n";
    const char* const dcTabB = "tabB = TabItem(\"b\", \"Beta\", [tb])\ntb = TextContent(\"Second tab body\")\n";
    const char* const dcTabC = "tabC = TabItem(\"c\", \"Gamma\", [tc])\ntc = TextContent(\"Third tab body\")\n";

    const char* const dcAccHead = "root = Stack([acc])\n"
                                  "acc = Accordion([q1, q2, q3])\n";
    const char* const dcQ1 = "q1 = AccordionItem(\"q1\", \"What is it?\", [a1])\na1 = TextContent(\"An instrument.\")\n";
    const char* const dcQ2 = "q2 = AccordionItem(\"q2\", \"Who is it for?\", [a2])\na2 = TextContent(\"Anyone.\")\n";
    const char* const dcQ3 = "q3 = AccordionItem(\"q3\", \"Does it cost?\", [a3])\na3 = TextContent(\"No.\")\n";

    /** Streams `text` one character at a time, a pass after each, as a live reply arrives. */
    void dcStreamChars (FmHarness& h, const juce::String& text)
    {
        for (int i = 0; i < text.length(); ++i)
        {
            h.panel.push (text.substring (i, i + 1));
            h.panel.flushForTesting();
        }
    }

    render::DisclosureView* dcView (FmHarness& h, const juce::String& address)
    {
        return dynamic_cast<render::DisclosureView*> (h.at (address));
    }

    bool dcShown (FmHarness& h, const juce::String& address)
    {
        auto* c = h.at (address);
        return c != nullptr && c->isVisible() && c->getParentComponent() != nullptr && c->getParentComponent()->isVisible();
    }
}

struct DisclosureTests : juce::UnitTest
{
    DisclosureTests() : juce::UnitTest ("Disclosure", "render") {}

    void runTest() override
    {
        beginTest ("firstTabActive: a full program shows the first tab, the others are hidden");
        {
            FmHarness h;
            h.load (juce::String (dcTabsHead) + dcTabA + dcTabB + dcTabC);
            auto* view = dcView (h, "tabs");
            expect (view != nullptr, "tabs is a Tabs");

            if (view == nullptr)
                return;

            expect (view->triggerLabels() == juce::StringArray ("Alpha", "Beta", "Gamma"), view->triggerLabels().joinIntoString (","));
            expectEquals (view->openIndex(), 0);
            expect (h.at ("tabA")->isVisible(), "the first tab's panel is shown");
            expect (! h.at ("tabB")->isVisible() && ! h.at ("tabC")->isVisible(), "the other panels are hidden");
            expect (h.at ("tb") != nullptr && h.at ("tb")->getParentComponent() == h.at ("tabB"), "a hidden tab keeps its live content");
            expectGreaterThan (h.at ("tabs")->getPreferredHeight (420), 40, "the strip and the panel have height");
            expect (view->triggerButton (0) != nullptr && view->triggerButton (0)->getWantsKeyboardFocus(), "the active trigger takes focus");
            expect (view->triggerButton (1) != nullptr && ! view->triggerButton (1)->getWantsKeyboardFocus(),
                    "only the active trigger is in the tab order (roving)");

            FmHarness empty;
            empty.load ("root = Stack([tabs])\ntabs = Tabs([])\n");
            expectEquals (empty.at ("tabs")->getPreferredHeight (420), 0, "no items: nothing rendered");
        }

        beginTest ("clickSelectsTab: a click shows that tab and hides the one before");
        {
            FmHarness h;
            h.load (juce::String (dcTabsHead) + dcTabA + dcTabB + dcTabC);
            auto* view = dcView (h, "tabs");
            expect (view != nullptr);

            if (view == nullptr)
                return;

            view->clickTrigger (1);
            expectEquals (view->openIndex(), 1);
            expect (h.at ("tabB")->isVisible() && ! h.at ("tabA")->isVisible(), "Beta's panel replaced Alpha's");

            view->triggerButton (2)->triggerClick();   // the real button, as a mouse click posts it
            fmPump();
            h.panel.flushForTesting();
            expectEquals (view->openIndex(), 2, "the trigger button itself selects");
            expect (h.at ("tabC")->isVisible() && ! h.at ("tabB")->isVisible());
        }

        beginTest ("arrowKeysMoveTabs: left and right move and activate (wrapping), Home and End jump, focus follows");
        {
            FmHarness h (true);
            h.load (juce::String (dcTabsHead) + dcTabA + dcTabB + dcTabC);
            auto* view = dcView (h, "tabs");
            auto* peer = h.window.getPeer();
            expect (view != nullptr && peer != nullptr);

            if (view == nullptr || peer == nullptr)
                return;

            view->triggerButton (0)->grabKeyboardFocus();
            expect (view->triggerButton (0)->hasKeyboardFocus (false), "the first trigger has the focus");

            const auto press = [&] (int key, int expected, const char* what)
            {
                peer->handleKeyPress (juce::KeyPress (key));
                h.panel.flushForTesting();
                expectEquals (view->openIndex(), expected, what);
                auto* b = view->triggerButton (expected);
                expect (b != nullptr && b->hasKeyboardFocus (false), juce::String (what) + ": the focus is on the active trigger");
            };

            press (juce::KeyPress::rightKey, 1, "right");
            press (juce::KeyPress::leftKey, 0, "left");
            press (juce::KeyPress::leftKey, 2, "left from the first wraps to the last");
            press (juce::KeyPress::rightKey, 0, "right from the last wraps to the first");
            press (juce::KeyPress::endKey, 2, "End");
            press (juce::KeyPress::homeKey, 0, "Home");
            expect (h.at ("tabA")->isVisible() && ! h.at ("tabC")->isVisible(), "the panels followed the keys");
        }

        beginTest ("tabsFollowStreamUntilClicked: the newest tab while it streams in, then the person's click holds");
        {
            FmHarness h;
            dcStreamChars (h, "root = Stack([tabs])\ntabs = Tabs([tabA, tabB, tabC, tabD])\n");
            dcStreamChars (h, dcTabA);
            auto* view = dcView (h, "tabs");
            expect (view != nullptr);

            if (view == nullptr)
                return;

            expectEquals (view->openIndex(), 0, "one tab: the first");
            dcStreamChars (h, dcTabB);
            expectEquals (view->openIndex(), 1, "Beta's content streamed last: Beta");
            dcStreamChars (h, dcTabC);
            expectEquals (view->openIndex(), 2, "Gamma's content streamed last: Gamma");
            expect (h.at ("tabC")->isVisible() && ! h.at ("tabA")->isVisible(), "the panel followed");

            view->clickTrigger (0);
            expectEquals (view->openIndex(), 0, "the click chose Alpha");
            dcStreamChars (h, "tabD = TabItem(\"d\", \"Delta\", [td])\ntd = TextContent(\"Fourth tab body\")\n");
            expectEquals (view->triggerLabels().size(), 4, "Delta arrived");
            expectEquals (view->openIndex(), 0, "after a click the stream no longer moves the selection");
            h.panel.end();
            h.panel.flushForTesting();
            expectEquals (view->openIndex(), 0);
        }

        beginTest ("tabsFollowContentGrowthInAnEarlierTab: the tab whose content grew last, not the newest tab");
        {
            FmHarness h;
            dcStreamChars (h, juce::String (dcTabsHead)
                                  + "tabA = TabItem(\"a\", \"Alpha\", [ta])\n" + dcTabB + dcTabC);
            auto* view = dcView (h, "tabs");
            expect (view != nullptr);

            if (view == nullptr)
                return;

            expectEquals (view->openIndex(), 2, "Gamma grew last");
            dcStreamChars (h, "ta = TextContent(\"Alpha's content arrives last\")\n");
            expectEquals (view->openIndex(), 0, "Alpha's content grew: Alpha, though Gamma is the newest tab");
            h.panel.end();
            h.panel.flushForTesting();
            expectEquals (view->openIndex(), 0);
        }

        beginTest ("tabsWholeChunkOrAfterTheStream: one chunk selects the first tab; growth after the stream does not move it");
        {
            FmHarness h;
            h.panel.push (juce::String (dcTabsHead) + dcTabA + dcTabB + dcTabC);   // every tab in one chunk, still streaming
            h.panel.flushForTesting();
            auto* view = dcView (h, "tabs");
            expect (view != nullptr);

            if (view == nullptr)
                return;

            expectEquals (view->openIndex(), 0, "every tab in one chunk: the first");
            h.panel.end();
            h.panel.flushForTesting();
            h.patch ("tc = TextContent(\"Third tab body, now much longer than it was\")\n");
            expectEquals (view->openIndex(), 0, "growth after the stream (a Query resolving, an edit) does not move it");
        }

        // Final review ledger 169 (a): section 12.1 drops only a null value (and argument validation drops a TabItem whose
        // value is null), so a tab whose value is "" is shown, and when its content grows last while streaming it is the
        // one selected; before the fix it was hidden, took the selection anyway, and settle() threw it back to the first.
        beginTest ("tabsEmptyValueIsShownAndFollowed: a \"\" value is a real value, and the stream follows that tab");
        {
            FmHarness h;
            dcStreamChars (h, juce::String (dcTabsHead) + dcTabA + dcTabC
                                  + "tabB = TabItem(\"\", \"Beta\", [tb])\ntb = TextContent(\"Second tab body that grows last\")\n");
            auto* view = dcView (h, "tabs");
            expect (view != nullptr);

            if (view == nullptr)
                return;

            expectEquals (view->triggerLabels().joinIntoString ("|"), juce::String ("Alpha|Beta|Gamma"), "the \"\" tab is kept");
            expectEquals (view->openIndex(), 1, "Beta grew last: Beta, not a reset to the first tab");
            h.panel.end();
            h.panel.flushForTesting();
        }

        // Ledger 169 (b): a mouse click selects without moving the keyboard focus to the new trigger by itself.
        beginTest ("tabsClickMovesFocusWithTheSelection: a click on another trigger takes the focus from the old one");
        {
            FmHarness h (true);
            h.load (juce::String (dcTabsHead) + dcTabA + dcTabB + dcTabC);
            auto* view = dcView (h, "tabs");
            expect (view != nullptr);

            if (view == nullptr)
                return;

            view->triggerButton (0)->grabKeyboardFocus();
            expect (view->triggerButton (0)->hasKeyboardFocus (false), "the first trigger has the focus");
            view->triggerButton (2)->triggerClick();
            fmPump();
            h.panel.flushForTesting();
            expectEquals (view->openIndex(), 2);
            expect (! view->triggerButton (0)->hasKeyboardFocus (false), "no focus ring left on the old trigger");
            expect (view->triggerButton (2)->hasKeyboardFocus (false), "the focus moved to the chosen trigger");
        }

        // Ledger 169 (d): a tab's panel is announced by its trigger, not its statement name.
        beginTest ("tabPanelTitleIsItsTrigger");
        {
            FmHarness h;
            h.load (juce::String (dcTabsHead) + dcTabA + dcTabB + dcTabC);
            expectEquals (h.at ("tabB")->getTitle(), juce::String ("Beta"));
        }

        // Ledger 169 (e), section 12.3: once the stream has ended, growth in another tab does not move a selection the
        // stream made (here the last tab, followed while streaming), as it does not move the first.
        beginTest ("tabsGrowthAfterTheStreamKeepsTheFollowedTab");
        {
            FmHarness h;
            dcStreamChars (h, juce::String (dcTabsHead) + dcTabA + dcTabB + dcTabC);
            auto* view = dcView (h, "tabs");
            expect (view != nullptr);

            if (view == nullptr)
                return;

            expectEquals (view->openIndex(), 2, "followed the stream to Gamma");
            h.panel.end();
            h.panel.flushForTesting();
            h.patch ("ta = TextContent(\"First tab body, now much longer than it was\")\n");
            expectEquals (view->openIndex(), 2, "Alpha grew after the stream: Gamma stays");
        }

        beginTest ("accordionSingleOpen: the first item opens on mount; opening another closes it");
        {
            FmHarness h;
            h.load (juce::String (dcAccHead) + dcQ1 + dcQ2 + dcQ3);
            auto* view = dcView (h, "acc");
            expect (view != nullptr, "acc is an Accordion");

            if (view == nullptr)
                return;

            expect (view->triggerLabels() == juce::StringArray ("What is it?", "Who is it for?", "Does it cost?"),
                    view->triggerLabels().joinIntoString (","));
            expectEquals (view->openIndex(), 0, "the first item is open on mount");
            expect (dcShown (h, "a1") && ! dcShown (h, "a2") && ! dcShown (h, "a3"), "only its content shows");
            view->clickTrigger (1);
            expectEquals (view->openIndex(), 1);
            expect (! dcShown (h, "a1") && dcShown (h, "a2") && ! dcShown (h, "a3"), "single open: the first closed");
            expect (h.at ("a1") != nullptr && h.at ("q1")->isParentOf (h.at ("a1")), "closed content stays live, inside its item");
        }

        beginTest ("accordionCollapsible: clicking the open item closes it; Enter and Space toggle too");
        {
            FmHarness h;
            h.load (juce::String (dcAccHead) + dcQ1 + dcQ2 + dcQ3);
            auto* view = dcView (h, "acc");
            expect (view != nullptr);

            if (view == nullptr)
                return;

            const auto open = h.at ("acc")->getPreferredHeight (420);
            view->clickTrigger (0);
            expectEquals (view->openIndex(), -1, "zero open is allowed");
            expect (! dcShown (h, "a1"), "its content is hidden");
            expectLessThan (h.at ("acc")->getPreferredHeight (420), open, "and takes no room");

            static_cast<juce::Component*> (view->triggerButton (2))->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey));
            fmPump();
            h.panel.flushForTesting();
            expectEquals (view->openIndex(), 2, "Space opens");
            static_cast<juce::Component*> (view->triggerButton (2))->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
            fmPump();
            h.panel.flushForTesting();
            expectEquals (view->openIndex(), -1, "Enter closes");
        }

        beginTest ("accordionOpensNewestUntilToggled: the newest item opens as each arrives, until the person toggles one");
        {
            FmHarness h;
            dcStreamChars (h, "root = Stack([acc])\nacc = Accordion([q1, q2, q3, q4])\n");
            dcStreamChars (h, dcQ1);
            auto* view = dcView (h, "acc");
            expect (view != nullptr);

            if (view == nullptr)
                return;

            expectEquals (view->openIndex(), 0, "the first item");
            dcStreamChars (h, dcQ2);
            expectEquals (view->openIndex(), 1, "the newest: the second");
            dcStreamChars (h, dcQ3);
            expectEquals (view->openIndex(), 2, "the newest: the third");
            expect (dcShown (h, "a3") && ! dcShown (h, "a2"), "its content shows, the one before closed");

            view->clickTrigger (0);
            expectEquals (view->openIndex(), 0, "the person opened the first");
            dcStreamChars (h, "q4 = AccordionItem(\"q4\", \"Where?\", [a4])\na4 = TextContent(\"Anywhere.\")\n");
            expectEquals (view->triggerLabels().size(), 4, "the fourth arrived");
            expectEquals (view->openIndex(), 0, "after a toggle, a new item does not open");
            h.panel.end();
            h.panel.flushForTesting();
        }
    }
};

static DisclosureTests disclosureTests;
