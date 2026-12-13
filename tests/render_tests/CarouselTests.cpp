#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

// Milestone 4, task 8: Carousel. Reference behaviour: docs/plans/research/m4-reference-behaviour.md section 15.

namespace
{
    const char* const crHead = "root = Stack([car])\n"
                               "car = Carousel([[a], [b], [c]])\n";
    const char* const crPages = "a = TextContent(\"Page A\")\nb = TextContent(\"Page B\")\nc = TextContent(\"Page C\")\n";

    /** Whether the page holding `c` (its slide) is the one shown. */
    bool crShown (juce::Component* c)  { return c != nullptr && c->isVisible() && c->getParentComponent() != nullptr && c->getParentComponent()->isVisible(); }

    render::CarouselView* crView (FmHarness& h)  { return dynamic_cast<render::CarouselView*> (h.at ("car")); }
}

struct CarouselTests : juce::UnitTest
{
    CarouselTests() : juce::UnitTest ("Carousel", "render") {}

    void runTest() override
    {
        beginTest ("nextAndPrevious: the buttons move exactly one item and the viewport follows");
        {
            FmHarness h;
            h.load (juce::String (crHead) + crPages);
            auto* view = crView (h);
            expect (view != nullptr, "car is a Carousel");

            if (view == nullptr)
                return;

            expectEquals (view->pageCount(), 3);
            expectEquals (view->currentIndex(), 0);
            expectGreaterThan (view->pageWidth(), 100, "each page is as wide as the viewport");
            expectEquals (view->viewPositionX(), 0);
            expect (crShown (h.at ("a")) && ! crShown (h.at ("b")) && ! crShown (h.at ("c")), "only the first page is shown");
            expectGreaterThan (h.at ("car")->getPreferredHeight (420), 0, "the carousel has height");

            view->pagerButton (true)->triggerClick();
            fmPump();
            expectEquals (view->currentIndex(), 1);
            expectEquals (view->viewPositionX(), view->pageWidth());
            expect (! crShown (h.at ("a")) && crShown (h.at ("b")), "page B is shown, page A hidden");
            expect (h.at ("a")->getParentComponent() != nullptr && h.at ("a")->getParentComponent()->getParentComponent() == h.at ("b")->getParentComponent()->getParentComponent(),
                    "a hidden page stays on the strip, live");

            view->pagerButton (true)->triggerClick();
            fmPump();
            expectEquals (view->currentIndex(), 2);
            expectEquals (view->viewPositionX(), 2 * view->pageWidth());

            view->pagerButton (false)->triggerClick();
            fmPump();
            expectEquals (view->currentIndex(), 1);
            expectEquals (view->viewPositionX(), view->pageWidth());
        }

        beginTest ("buttonsDisabledAtEnds: previous is off on the first page, next on the last, both hidden for one page");
        {
            FmHarness h;
            h.load (juce::String (crHead) + crPages);
            auto* view = crView (h);

            if (view == nullptr)
                return expect (false, "car is a Carousel");

            expect (view->pagerButton (true)->isVisible() && view->pagerButton (false)->isVisible(), "both buttons shown");
            expect (! view->pagerButton (false)->isEnabled(), "previous is off on the first page");
            expect (view->pagerButton (true)->isEnabled(), "next is on");

            view->showNext();
            view->showNext();
            expect (view->pagerButton (false)->isEnabled(), "previous is on");
            expect (! view->pagerButton (true)->isEnabled(), "next is off on the last page");

            view->showNext();
            expectEquals (view->currentIndex(), 2, "next past the end does nothing");
            view->showPrevious();
            view->showPrevious();
            view->showPrevious();
            expectEquals (view->currentIndex(), 0, "previous before the start does nothing");

            FmHarness one;
            one.load ("root = Stack([car])\ncar = Carousel([[a]])\na = TextContent(\"Only\")\n");
            auto* single = crView (one);

            if (single == nullptr)
                return expect (false, "a one-page Carousel");

            expect (! single->pagerButton (true)->isVisible() && ! single->pagerButton (false)->isVisible(), "no buttons for one page");

            FmHarness none;
            none.load ("root = Stack([car])\ncar = Carousel([])\n");
            expectEquals (none.at ("car")->getPreferredHeight (420), 0, "no items: nothing rendered");
        }

        beginTest ("childAddedWhileStreamingKeepsPosition: a page that arrives later does not move the position");
        {
            FmHarness h;
            h.panel.push (juce::String (crHead) + "a = TextContent(\"Page A\")\nb = TextContent(\"Page B\")\n");
            h.panel.flushForTesting();
            auto* view = crView (h);

            if (view == nullptr)
                return expect (false, "car is a Carousel while streaming");

            expectEquals (view->pageCount(), 2, "c is not defined yet");
            view->showNext();
            expectEquals (view->currentIndex(), 1);
            auto* b = h.at ("b");

            h.panel.push ("c = TextContent(\"Page C\")\n");
            h.panel.flushForTesting();
            expectEquals (view->pageCount(), 3, "c arrived");
            expectEquals (view->currentIndex(), 1, "the position did not move");
            expect (h.at ("b") == b && crShown (b), "page B is the same live page, still shown");
            expect (view->pagerButton (true)->isEnabled(), "next is now on");
            h.panel.end();
            h.panel.flushForTesting();
            expectEquals (view->currentIndex(), 1);
        }

        beginTest ("slidesAreGrouped: an inner array is one page, its components stacked");
        {
            FmHarness h;
            h.load ("root = Stack([car])\ncar = Carousel([[a, b], [c]])\n" + juce::String (crPages));
            auto* view = crView (h);

            if (view == nullptr)
                return expect (false, "car is a Carousel");

            expectEquals (view->pageCount(), 2, "two slides, three components");
            expect (h.at ("a")->getParentComponent() == h.at ("b")->getParentComponent(), "a and b share a page");
            expect (h.at ("a")->getParentComponent() != h.at ("c")->getParentComponent(), "c is on the next page");
            expect (crShown (h.at ("a")) && crShown (h.at ("b")), "the first slide is shown");
            expectGreaterThan (h.at ("b")->getY(), h.at ("a")->getY(), "b is stacked under a");
            expect (! h.at ("c")->getParentComponent()->isVisible(), "the second slide is hidden");
            view->showNext();
            expect (h.at ("c")->getParentComponent()->isVisible() && ! h.at ("a")->getParentComponent()->isVisible(), "paging swaps the slides");
        }

        beginTest ("laterChildInShorterSlideIsLaidOut: a component arriving in a slide that is not the tallest gets bounds");
        {
            FmHarness h;
            h.panel.push ("root = Stack([car])\ncar = Carousel([[a, b], [c, d, e]])\n"
                          "a = TextContent(\"Page A\")\nc = TextContent(\"Page C\")\nd = TextContent(\"Page D\")\ne = TextContent(\"Page E\")\n");
            h.panel.flushForTesting();
            h.panel.push ("b = TextContent(\"Page B\")\n");
            h.panel.flushForTesting();
            auto* view = crView (h);

            if (view == nullptr || h.at ("b") == nullptr)
                return expect (false, "car and b exist");

            expectEquals (view->pageCount(), 2);
            expectGreaterThan (h.at ("b")->getHeight(), 0, "b has a height although its slide is not the tallest");
            expectGreaterThan (h.at ("b")->getY(), h.at ("a")->getY(), "b sits under a");
            expectGreaterThan (h.at ("c")->getHeight(), 0);
        }

        // Final review ledger 182: [[a, a, b]] is ONE written slide of three, but the second `a` is refused, so two
        // children arrive. Cutting by the written sizes would give one page; the fallback gives two, one per child.
        beginTest ("countMismatchFallsBackToOnePagePerChild: a refused duplicate reference gives one page per child");
        {
            FmHarness h;
            h.load ("root = Stack([car])\ncar = Carousel([[a, a, b]])\n" + juce::String (crPages));
            auto* view = crView (h);

            if (view == nullptr)
                return expect (false, "car is a Carousel");

            expectEquals (view->pageCount(), 2, "one page per child, not the one slide written");
            expect (crShown (h.at ("a")) && ! crShown (h.at ("b")), "a alone on the first page");
            view->showNext();
            expect (crShown (h.at ("b")) && ! crShown (h.at ("a")), "b alone on the second page");
            view->showNext();
            view->showNext();
            expectEquals (view->currentIndex(), view->pageCount() - 1, "the index is clamped into range");
            h.patch ("car = Carousel([[b]])\n");
            expectEquals (view->pageCount(), 1);
            expectEquals (view->currentIndex(), 0, "clamped after the children shrank");
        }

        beginTest ("shrinkClampsToLastPage: fewer children than the position puts it on the last page");
        {
            FmHarness h;
            h.load (juce::String (crHead) + crPages);
            auto* view = crView (h);

            if (view == nullptr)
                return expect (false, "car is a Carousel");

            view->showNext();
            view->showNext();
            h.patch ("car = Carousel([[a], [b]])\n");
            expectEquals (view->pageCount(), 2);
            expectEquals (view->currentIndex(), 1, "clamped to the last child");
            expectEquals (view->viewPositionX(), view->pageWidth());
            expect (crShown (h.at ("b")), "the last page is shown");
        }
    }
};

static CarouselTests carouselTests;
