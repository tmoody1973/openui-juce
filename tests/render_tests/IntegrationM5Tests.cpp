#include "FormTestHarness.h"
#include "GalleryCatalog.h"
#include <openui_juce/components/cards/Calendar.h>
#include <openui_juce/components/charts/ChartFrame.h>
#include <typeinfo>

using namespace openui;
using namespace openui::formtest;

// Milestone 5, task 4.1 (MOO-952): the 82 components together. Review Focus 5: every gallery sample streamed into a panel
// 320 px wide stays inside its bounds. Review Focus 3: a theme switch with a Modal, a date picker popover and a chart tooltip
// all open keeps all three open on the same instances, each painting in the new theme.

namespace
{
    /** Everything wrong with the descendants of `parent`: a negative size, or a shown child outside its parent's bounds.
        A child that is hidden, or has no area, draws nothing and is skipped with all it holds. A Viewport's viewed component
        is larger than the Viewport by design: it is not held to the Viewport's bounds, but its own children are held to it.

        Two JUCE ListBox parts overflow by design and are excluded by name (juce_ListBox.cpp, JUCE 9.0.7):
        - a ListBox header (a Table's column header) is sized max(list width, content width) and moved with the horizontal
          scroll (:427-431), as a viewed component is; its children are still held to it.
        - a pooled row past the last item: the list keeps 4 + visibleHeight / rowHeight row components (:396) and places each
          at row * rowHeight whatever the item count (:416), while the content is itemCount * rowHeight tall (:374). Only a
          row lying wholly below the content is excused; the content clips it, so it never paints. */
    void imBoundsProblems (juce::Component& parent, const juce::String& path, juce::StringArray& out, int& checked)
    {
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

            if (! child->isVisible() || child->getBounds().isEmpty())
                continue;

            ++checked;
            const bool viewed = viewport != nullptr && child == viewport->getViewedComponent();
            const bool header = list != nullptr && child == list->getHeaderComponent();
            const bool pooledRow = listContent && child->getY() >= parent.getHeight();

            if (! viewed && ! header && ! pooledRow && ! parent.getLocalBounds().contains (child->getBounds()))
                out.add (where + " at " + child->getBounds().toString() + " is outside " + parent.getLocalBounds().toString());

            imBoundsProblems (*child, where, out, checked);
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
    }

    void everySampleAt320()
    {
        beginTest ("everySampleAt320: every gallery sample streamed one character at a time into a 320 px panel: no diagnostics, a height, every descendant inside its parent");
        int samples = 0, descendants = 0;

        for (const auto& sample : gallery::componentSamples())
        {
            if (sample.chunks.empty())
                continue;

            ++samples;
            const auto& program = sample.chunks.front();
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
            fmWaitFor ([&h] { return h.panel.pendingImagesForTesting() == 0; });
            fmPump();   // the decoded images' posted callbacks, which re-measure
            h.panel.flushForTesting();

            expectEquals ((int) h.panel.diagnostics().size(), 0, sample.title + ": no diagnostics");
            const auto& evaluated = h.panel.runtime().current();
            auto* root = h.panel.reconciler().find (evaluated.entry.isNotEmpty() ? evaluated.entry : juce::String ("(root)"));
            expect (root != nullptr && root->getPreferredHeight (320) > 0, sample.title + ": the root has a height at 320");

            juce::StringArray problems;
            imBoundsProblems (h.panel, sample.title, problems, descendants);
            expect (problems.isEmpty(), sample.title + ": " + problems.joinIntoString ("; "));
        }

        expect (samples > 0, "the sweep streamed something");
        logMessage ("at 320 px: " + juce::String (samples) + " samples, " + juce::String (descendants) + " shown descendants checked");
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

        auto* modal = dynamic_cast<render::ModalView*> (h.at ("dlg"));
        auto* picker = dynamic_cast<render::cards::DatePickerView*> (h.at ("dp"));
        auto* chart = dynamic_cast<render::charts::ChartFrame*> (h.at ("chart"));
        expect (modal != nullptr && picker != nullptr && chart != nullptr, "a Modal, a DatePicker and a BarChart");

        if (modal == nullptr || picker == nullptr || chart == nullptr)
            return;

        auto& card = modal->modalContent();
        auto& overlay = h.panel.overlay();
        h.panel.setState ("$show", true);   // open the modal
        h.panel.flushForTesting();
        expect (overlay.isShowing (card), "the Modal is open");

        picker->openCalendar();   // open the popover
        auto* calendar = picker->calendar();
        expect (calendar != nullptr && overlay.popoverContent() == calendar, "the calendar is open in the popover layer");

        chart->hoverAt (chart->plotBounds().getCentre());   // hover a bar
        const auto hovered = chart->hoverTarget();
        const auto tip = chart->tooltipBounds();
        expect (hovered.valid() && ! tip.isEmpty(), "a bar is hovered and its tooltip shows");

        if (calendar == nullptr || ! hovered.valid() || tip.isEmpty())
            return;

        for (const auto th : { theme::Theme::light, theme::Theme::dark, theme::Theme::highContrast, theme::Theme::light })
        {
            const juce::String when (imName (th));

            if (th != h.panel.theme())
            {
                h.panel.setTheme (th);
                fmPump();   // anything the switch posted (a dismissal would be) has run
                h.panel.flushForTesting();
            }

            const auto& tokens = theme::tokensFor (th);
            expect (h.at ("dlg") == dynamic_cast<render::RenderedComponent*> (modal) && overlay.isShowing (card), when + ": the same Modal is open");
            expect (picker->calendar() == calendar && overlay.popoverContent() == calendar, when + ": the same calendar is open");
            expect (overlay.getIndexOfChildComponent (calendar) > overlay.getIndexOfChildComponent (&card), when + ": the calendar is above the Modal");
            expect (h.at ("chart") == chart && chart->hoverTarget().index == hovered.index && chart->tooltipBounds() == tip,
                    when + ": the same chart shows the same tooltip");

            // The card's ground, in its left padding (x 6 of 12) half way down: no text, no border, no child there.
            const auto ground = imPaint (card).getPixelAt (6, card.getHeight() / 2);
            expect (ground == tokens.panel, when + ": the modal paints " + ground.toDisplayString (true) + ", the panel token is "
                                                + tokens.panel.toDisplayString (true));
            expect (theme::themeOf (*calendar).ground == tokens.ground, when + ": the calendar reads this theme's tokens");

            // As ChartCoreTests' themeSwitchKeepsTooltip: the tooltip's box is the field token, within 2 for its antialiased fill.
            const auto box = imPaint (*chart).getPixelAt (tip.getX() + 3, tip.getCentreY());
            const auto near = std::abs (box.getRed() - tokens.field.getRed()) <= 2 && std::abs (box.getGreen() - tokens.field.getGreen()) <= 2
                              && std::abs (box.getBlue() - tokens.field.getBlue()) <= 2;
            expect (near, when + ": the tooltip paints " + box.toDisplayString (true) + ", the field token is " + tokens.field.toDisplayString (true));
        }

        expect (h.panel.theme() == theme::Theme::light, "back to light");
    }
};

static IntegrationM5Tests integrationM5Tests;
