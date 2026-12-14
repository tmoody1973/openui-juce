#include "FormTestHarness.h"
#include "GalleryCatalog.h"
#include <openui_juce/components/cards/Calendar.h>
#include <openui_juce/components/charts/ChartFrame.h>
#include <map>
#include <typeinfo>
#include <utility>

using namespace openui;
using namespace openui::formtest;

// Milestone 5, task 4.1 (MOO-952): the 82 components together. Review Focus 5: every gallery sample streamed into a panel
// 320 px wide stays inside its bounds. Review Focus 3: a theme switch with a Modal, a date picker popover and a chart tooltip
// all open keeps all three open on the same instances, each painting in the new theme.

namespace
{
    /** What a walk over a tree found: the problems, how many shown descendants it checked, and how often each named
        exclusion was used (for the report). */
    struct ImSweep
    {
        juce::StringArray problems;
        int checked = 0;
        std::map<juce::String, int> excused;
    };

    /** Why a shown child with a zero-area box is by design, or "" when it is not (then it is a failure). Design 6.3: a component
        whose own measuring says it renders nothing in the flow is left out by its Stack at 0,0 with no size (Layout.cpp:189-190
        for a row, :301-302 for a column, :368-371). Only the classes below count, each by its own override, and only when it
        measures 0 along both axes, now, at the parent's width. The default getPreferredWidth and getPreferredHeight return
        getWidth() and getHeight(), which are 0 for anything at 0 x 0, so they are no evidence: a chart frame, or any other
        component left at 0 x 0 by a stale layout, is not excused. */
    juce::String imZeroAreaReason (juce::Component& child)
    {
        static const std::pair<const char*, const char*> byDesign[] = {
            { "MoModal", "a Modal in the flow (Modal.cpp:222-223)" },
            { "RoundSlicePart", "a Slice placed directly in a Stack (RoundCharts.cpp:24-25)" },
            { "LayoutStackComponent", "a Stack with nothing to show (Layout.cpp:439-463)" },
        };

        auto* rendered = dynamic_cast<render::RenderedComponent*> (&child);
        auto* parent = child.getParentComponent();

        if (rendered == nullptr || parent == nullptr)
            return {};

        const juce::String type (typeid (child).name());
        const auto width = parent->getWidth();

        for (const auto& [name, why] : byDesign)
            if (type.contains (name) && rendered->getPreferredHeight (width) == 0 && rendered->getPreferredWidth (width) == 0)
                return juce::String ("renders nothing in the flow (design 6.3): ") + why;

        return {};
    }

    /** Everything wrong with the descendants of `parent`: a negative size, a shown child with no area (unless
        imZeroAreaReason names why it is by design), or a shown child outside its parent's bounds. A hidden child draws
        nothing and is skipped with all it holds; so is a zero-area child, after it is reported or excused. A Viewport's
        viewed component is larger than the Viewport by design: it is not held to the Viewport's bounds, but its own
        children are held to it.

        Two JUCE ListBox parts overflow by design and are excluded by name (juce_ListBox.cpp, JUCE 9.0.7):
        - a ListBox header (a Table's column header) is sized max(list width, content width) and moved with the horizontal
          scroll (:427-431), as a viewed component is; its children are still held to it.
        - a pooled row past the last item: the list keeps 4 + visibleHeight / rowHeight row components (:396) and places each
          at row * rowHeight whatever the item count (:416), while the content is itemCount * rowHeight tall (:374). Only a
          row lying wholly below the content is excused; the content clips it, so it never paints. */
    void imBoundsProblems (juce::Component& parent, const juce::String& path, ImSweep& sweep)
    {
        auto& out = sweep.problems;
        auto* viewport = dynamic_cast<juce::Viewport*> (parent.getParentComponent());
        auto* list = dynamic_cast<juce::ListBox*> (&parent);
        // A viewed component's parent is the Viewport's content holder; the Viewport is the one above that.
        auto* holder = parent.getParentComponent();
        auto* listViewport = holder != nullptr ? dynamic_cast<juce::Viewport*> (holder->getParentComponent()) : nullptr;
        const bool listContent = listViewport != nullptr && &parent == listViewport->getViewedComponent()
                                 && dynamic_cast<juce::ListBox*> (listViewport->getParentComponent()) != nullptr;

        for (auto* child : parent.getChildren())
        {
            const auto where = path + "/" + (child->getComponentID().isNotEmpty() ? child->getComponentID()
                                                                                   : juce::String (typeid (*child).name()));

            if (child->getWidth() < 0 || child->getHeight() < 0)
                out.add (where + " has a negative size " + child->getBounds().toString());

            if (! child->isVisible())
                continue;

            ++sweep.checked;

            if (child->getBounds().isEmpty())   // nothing inside a box with no area can paint: JUCE clips children to it
            {
                const auto reason = imZeroAreaReason (*child);

                if (reason.isEmpty())
                    out.add (where + " is shown with no area " + child->getBounds().toString());
                else
                    ++sweep.excused[reason];

                continue;
            }

            const bool viewed = viewport != nullptr && child == viewport->getViewedComponent();
            const bool header = list != nullptr && child == list->getHeaderComponent();
            const bool pooledRow = listContent && child->getY() >= parent.getHeight();
            sweep.excused["ListBox header"] += header ? 1 : 0;
            sweep.excused["ListBox pooled row below the last item"] += pooledRow ? 1 : 0;

            if (! viewed && ! header && ! pooledRow && ! parent.getLocalBounds().contains (child->getBounds()))
                out.add (where + " at " + child->getBounds().toString() + " is outside " + parent.getLocalBounds().toString());

            imBoundsProblems (*child, where, sweep);
        }
    }

    juce::Image imPaint (juce::Component& c)
    {
        juce::Image img (juce::Image::ARGB, std::max (1, c.getWidth()), std::max (1, c.getHeight()), true);
        juce::Graphics g (img);
        c.paintEntireComponent (g, false);
        return img;
    }

    const char* imName (theme::Theme t)
    {
        return t == theme::Theme::light ? "light" : t == theme::Theme::dark ? "dark" : "highContrast";
    }
}

struct IntegrationM5Tests : juce::UnitTest
{
    IntegrationM5Tests() : juce::UnitTest ("M5 integration", "render") {}

    void runTest() override
    {
        everySampleAt320();
        themeSwitchWithModalPopoverAndTooltipOpen();
        overlaysOpenAt320();
    }

    void logExcused (const juce::String& where, const ImSweep& sweep)
    {
        for (const auto& [reason, count] : sweep.excused)
            if (count > 0)
                logMessage (where + ": excused " + juce::String (count) + " x " + reason);
    }

    void everySampleAt320()
    {
        beginTest ("everySampleAt320: every gallery sample streamed one character at a time into a 320 px panel: no diagnostics, a height, every descendant inside its parent");
        const auto all = gallery::componentSamples();
        int samples = 0;
        ImSweep sweep;

        for (const auto& sample : all)
        {
            ++samples;
            const auto& program = sample.chunks.front();   // every sample is one chunk (GalleryCatalog.cpp)
            FmHarness h;
            h.panel.setImageFetcher (fmCannedImages());   // no network: a small PNG for every image URL
            h.panel.setSize (320, 600);

            for (int i = 0; i < program.length(); ++i)
            {
                h.panel.push (program.substring (i, i + 1));
                h.panel.flushForTesting();
            }

            h.panel.end();
            h.panel.flushForTesting();
            expect (fmWaitFor ([&h] { return h.panel.pendingImagesForTesting() == 0; }), sample.title + ": every image settled");
            fmPump();   // the decoded images' posted callbacks, which re-measure
            h.panel.flushForTesting();

            expectEquals ((int) h.panel.diagnostics().size(), 0, sample.title + ": no diagnostics");
            const auto& evaluated = h.panel.runtime().current();
            auto* root = h.panel.reconciler().find (evaluated.entry.isNotEmpty() ? evaluated.entry : juce::String ("(root)"));
            expect (root != nullptr && root->getPreferredHeight (320) > 0, sample.title + ": the root has a height at 320");

            const auto before = sweep.problems.size();
            imBoundsProblems (h.panel, sample.title, sweep);
            juce::StringArray mine;

            for (int i = before; i < sweep.problems.size(); ++i)
                mine.add (sweep.problems[i]);

            expect (mine.isEmpty(), sample.title + ": " + mine.joinIntoString ("; "));
        }

        expectEquals (samples, (int) all.size(), "every gallery sample was streamed");
        expect (samples > 0, "the gallery has samples");
        logMessage ("at 320 px: " + juce::String (samples) + " samples, " + juce::String (sweep.checked) + " shown descendants checked");
        logExcused ("at 320 px", sweep);
    }

    void themeSwitchWithModalPopoverAndTooltipOpen()
    {
        beginTest ("themeSwitchWithModalPopoverAndTooltipOpen: light, dark, high contrast and back with all three open: same instances, the new tokens");
        FmHarness h;
        h.load ("$show = false\n"
                "root = Stack([dlg, chart])\n"
                "dlg = Modal(\"Pick a day\", $show, [dp])\n"
                "dp = DatePicker(\"when\", \"single\", {}, \"2026-03-07\")\n"
                "chart = BarChart([\"Q1\", \"Q2\", \"Q3\"], [Series(\"Sales\", [12, 19, 15])])\n");

        // SafePointers: a freed component reads as null, so a rebuilt one at the same address cannot pass for the old one.
        const juce::Component::SafePointer<render::RenderedComponent> modalComp (h.at ("dlg")), pickerComp (h.at ("dp"));
        const juce::Component::SafePointer<render::charts::ChartFrame> chart (dynamic_cast<render::charts::ChartFrame*> (h.at ("chart")));
        auto* modal = dynamic_cast<render::ModalView*> (modalComp.getComponent());
        auto* picker = dynamic_cast<render::cards::DatePickerView*> (pickerComp.getComponent());
        expect (modal != nullptr && picker != nullptr && chart != nullptr, "a Modal, a DatePicker and a BarChart");

        if (modal == nullptr || picker == nullptr || chart == nullptr)
            return;

        const juce::Component::SafePointer<juce::Component> card (&modal->modalContent());
        auto& overlay = h.panel.overlay();
        h.panel.setState ("$show", true);   // open the modal
        h.panel.flushForTesting();
        expect (overlay.isShowing (*card), "the Modal is open");

        picker->openCalendar();   // open the popover
        const juce::Component::SafePointer<juce::Component> calendar (picker->calendar());
        expect (calendar != nullptr && overlay.popoverContent() == calendar.getComponent(), "the calendar is open in the popover layer");

        chart->hoverAt (chart->plotBounds().getCentre());   // hover a bar
        const auto hovered = chart->hoverTarget();
        const auto tip = chart->tooltipBounds();
        expect (hovered.valid() && ! tip.isEmpty(), "a bar is hovered and its tooltip shows");

        if (calendar == nullptr || ! hovered.valid() || tip.isEmpty())
            return;

        auto* const modalAt = modalComp.getComponent();
        auto* const pickerAt = pickerComp.getComponent();
        auto* const chartAt = chart.getComponent();
        auto* const cardAt = card.getComponent();
        auto* const calendarAt = calendar.getComponent();

        for (const auto th : { theme::Theme::light, theme::Theme::dark, theme::Theme::highContrast, theme::Theme::light })
        {
            const juce::String when (imName (th));

            if (th != h.panel.theme())
            {
                h.panel.setTheme (th);
                fmPump();   // anything the switch posted (a dismissal would be) has run
                h.panel.flushForTesting();
            }

            const bool alive = modalComp != nullptr && pickerComp != nullptr && chart != nullptr && card != nullptr && calendar != nullptr;
            expect (alive, when + ": the Modal, the picker, the chart, the card and the calendar are all still alive");

            if (! alive)
                return;

            expect (h.at ("dlg") == modalAt && modalComp.getComponent() == modalAt && card.getComponent() == cardAt
                        && overlay.isShowing (*card), when + ": the same Modal is open");
            expect (h.at ("dp") == pickerAt && picker->calendar() == calendarAt && overlay.popoverContent() == calendarAt,
                    when + ": the same calendar is open");
            expect (overlay.getIndexOfChildComponent (calendarAt) > overlay.getIndexOfChildComponent (cardAt), when + ": the calendar is above the Modal");
            expect (h.at ("chart") == chartAt && chart->hoverTarget().index == hovered.index && chart->tooltipBounds() == tip,
                    when + ": the same chart shows the same tooltip");

            const auto& tokens = theme::tokensFor (th);

            // The card's and the calendar's ground, each in its 12 px left padding (x 6) half way down: no text, border or child.
            const auto ground = imPaint (*card).getPixelAt (6, card->getHeight() / 2);
            expect (ground == tokens.panel, when + ": the modal paints " + ground.toDisplayString (true) + ", the panel token is "
                                                + tokens.panel.toDisplayString (true));
            const auto calendarGround = imPaint (*calendar).getPixelAt (6, calendar->getHeight() / 2);
            expect (calendarGround == tokens.panel, when + ": the calendar paints " + calendarGround.toDisplayString (true)
                                                        + ", the panel token is " + tokens.panel.toDisplayString (true));

            // As ChartCoreTests' themeSwitchKeepsTooltip: the tooltip's box is the field token, within 2 for its antialiased fill.
            const auto box = imPaint (*chart).getPixelAt (tip.getX() + 3, tip.getCentreY());
            const auto near = std::abs (box.getRed() - tokens.field.getRed()) <= 2 && std::abs (box.getGreen() - tokens.field.getGreen()) <= 2
                              && std::abs (box.getBlue() - tokens.field.getBlue()) <= 2;
            expect (near, when + ": the tooltip paints " + box.toDisplayString (true) + ", the field token is " + tokens.field.toDisplayString (true));
        }

        expect (h.panel.theme() == theme::Theme::light, "back to light");
    }

    void overlaysOpenAt320()
    {
        beginTest ("overlaysOpenAt320: a Modal holding a DatePicker with its calendar open, in a 320 px panel: both inside the overlay host, nothing negative");
        FmHarness h;
        h.panel.setSize (320, 600);
        h.load ("$show = false\n"
                "root = Stack([dlg])\n"
                "dlg = Modal(\"Pick a day for the delivery\", $show, [dp])\n"
                "dp = DatePicker(\"when\", \"single\", {}, \"2026-03-07\")\n");
        auto* modal = dynamic_cast<render::ModalView*> (h.at ("dlg"));
        auto* picker = dynamic_cast<render::cards::DatePickerView*> (h.at ("dp"));
        expect (modal != nullptr && picker != nullptr, "a Modal and a DatePicker");

        if (modal == nullptr || picker == nullptr)
            return;

        auto& overlay = h.panel.overlay();
        auto& card = modal->modalContent();
        h.panel.setState ("$show", true);
        h.panel.flushForTesting();
        picker->openCalendar();
        auto* calendar = picker->calendar();
        expect (overlay.isShowing (card) && calendar != nullptr && overlay.popoverContent() == calendar, "the Modal and its calendar are open");

        if (calendar == nullptr)
            return;

        expect (overlay.getBounds() == h.panel.getLocalBounds(), "the overlay host covers the panel: " + overlay.getBounds().toString());
        expect (overlay.getLocalBounds().contains (card.getBounds()), "the Modal card fits the host: " + card.getBounds().toString());
        expect (overlay.getLocalBounds().contains (calendar->getBounds()), "the calendar fits the host: " + calendar->getBounds().toString());

        ImSweep sweep;
        imBoundsProblems (h.panel, "overlays at 320", sweep);
        expect (sweep.problems.isEmpty(), sweep.problems.joinIntoString ("; "));
        expect (sweep.checked > 0, "the walk reached the overlay");
        logExcused ("overlays at 320", sweep);
    }
};

static IntegrationM5Tests integrationM5Tests;
