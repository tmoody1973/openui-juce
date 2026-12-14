#include "ChartTestSupport.h"
#include "../FormTestHarness.h"

#include <openui_juce/components/charts/BarCharts.h>

#include <cmath>

// Milestone 5, Track 1, task 1.3 (MOO-949): BarChart, HorizontalBarChart and Series against the reference
// (docs/plans/research/m5-reference-behaviour.md sections 1, 5 and 6) and docs/plans/m5-rulings-charts.md. Charts are built
// straight from their props and painted into a juce::Image; the one Panel test streams a program. No test opens a window.
namespace
{
    juce::var barProps (juce::var labels, juce::var series, const juce::String& variant = {})
    {
        auto props = ccProps (labels, series);

        if (variant.isNotEmpty())
            props.getDynamicObject()->setProperty ("variant", variant);

        return props;
    }

    template <typename Chart>
    std::unique_ptr<Chart> barBuild (const juce::var& props, int width)
    {
        auto chart = std::make_unique<Chart>();
        chart->update ({ props, {} }, RenderContext {});
        chart->setSize (width, chart->getPreferredHeight (width));
        return chart;
    }

    juce::var barLabels (int n)
    {
        juce::Array<juce::var> a;

        for (int i = 0; i < n; ++i)
            a.add ("Cat " + juce::String (i));

        return a;
    }

    juce::var barValues (int n, double scale = 1.0)
    {
        juce::Array<juce::var> a;

        for (int i = 0; i < n; ++i)
            a.add (scale * (i + 1));

        return a;
    }

    bool barFinite (juce::Rectangle<float> r)
    {
        return std::isfinite (r.getX()) && std::isfinite (r.getY()) && std::isfinite (r.getWidth()) && std::isfinite (r.getHeight())
               && r.getWidth() >= 0.0f && r.getHeight() >= 0.0f;
    }

    int barInk (const juce::Image& img, juce::Rectangle<int> area, juce::Colour ground)
    {
        int n = 0;   // any pixel that is not the ground, however faint (muted text is close to it)

        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
                n += ccNear (img.getPixelAt (x, y), ground, 3) ? 0 : 1;

        return n;
    }
}

class BarChartTests final : public juce::UnitTest
{
public:
    BarChartTests() : juce::UnitTest ("Bar charts", "render") {}

    void runTest() override
    {
        verticalGeometry();
        stackedAndNegative();
        tooltipAndHover();
        emptyAndZero();
        horizontalGeometry();
        horizontalStackedAndScroll();
        paintedLines();
        registered();
        cleanups();
    }

private:
    //==================================================================================================================
    void verticalGeometry()
    {
        beginTest ("barGeometry: band 0.2 / 0.1, width at most 16, centred, on the zero line, at 600 and 320");
        for (auto width : { 600, 320 })
            for (auto rows : { 1, 3, 12 })
            {
                const auto chart = barBuild<BarChart> (barProps (barLabels (rows), ccList ({ ccSeries ("A", barValues (rows)) })), width);
                const auto plot = chart->plotBounds();
                const auto marks = chart->barMarks();
                const auto step = plot.getWidth() / (float) rows;
                const auto label = juce::String (width) + "x" + juce::String (rows);
                expectEquals ((int) marks.size(), rows, label + ": one bar per category");

                for (const auto& m : marks)
                {
                    expect (barFinite (m.rect), label + ": finite geometry");
                    expect (m.rect.getWidth() <= BarFrame::maxBarWidth + 0.01f, label + ": width capped at 16");
                    expectWithinAbsoluteError (m.rect.getCentreX(), plot.getX() + ((float) m.row + 0.5f) * step, 0.05f, label + ": centred in its band");
                    expect (m.rect.getX() >= plot.getX() + (float) m.row * step + 0.1f * step - 0.05f, label + ": inside the band padding");
                    expectWithinAbsoluteError (m.rect.getBottom(), plot.getBottom(), 0.05f, label + ": sits on the zero line");
                    expect (m.rounded, label + ": a grouped bar rounds its top");
                }

                if (rows == 1)
                    expectWithinAbsoluteError (marks[0].rect.getWidth(), 16.0f, 0.01f, label + ": a wide band gives the 16 px cap");

                if (rows >= 3)
                    expectWithinAbsoluteError (marks[2].rect.getHeight() / marks[0].rect.getHeight(), 3.0f, 0.01f, label + ": height is proportional");
            }

        beginTest ("barGeometry: grouped series sit on the inner band, padding 0.05 inner and outer (BarSeries.tsx:63)");
        for (auto width : { 600, 320 })
        {
            const auto chart = barBuild<BarChart> (barProps (barLabels (3), ccList ({ ccSeries ("A", barValues (3)), ccSeries ("B", barValues (3, 2.0)) })), width);
            const auto plot = chart->plotBounds();
            const BandScale band { 3, { plot.getX(), plot.getRight() }, 0.2, 0.1 };
            const auto marks = chart->barMarks();
            expectEquals ((int) marks.size(), 6);
            const BandScale inner { 2, { band (0), band (0) + band.bandwidth() }, 0.05, 0.05 };

            for (const auto& m : marks)
            {
                const BandScale rowInner { 2, { band (m.row), band (m.row) + band.bandwidth() }, 0.05, 0.05 };
                const auto centre = rowInner (m.series) + rowInner.bandwidth() / 2.0;
                expectWithinAbsoluteError ((double) m.rect.getCentreX(), centre, 0.05, "each bar is centred in its inner slot");
                expectWithinAbsoluteError ((double) m.rect.getWidth(), std::min (inner.bandwidth(), 16.0), 0.05, "and as wide as the slot, capped at 16");
            }

            expectWithinAbsoluteError ((double) (marks[1].rect.getCentreX() - marks[0].rect.getCentreX()), inner.step(), 0.05, "centres are one inner step apart");
            expectWithinAbsoluteError (0.5 * (double) (marks[0].rect.getCentreX() + marks[1].rect.getCentreX()), band (0) + band.bandwidth() / 2.0, 0.05, "the pair is centred in the band");

            chart->toggleSeries (1);
            expectEquals ((int) chart->barMarks().size(), 3, "a hidden series draws nothing");
            const BandScale one { 1, { band (0), band (0) + band.bandwidth() }, 0.05, 0.05 };
            expectWithinAbsoluteError ((double) chart->barMarks()[0].rect.getCentreX(), one (0) + one.bandwidth() / 2.0, 0.05, "the survivor takes the whole band");
        }
    }

    void stackedAndNegative()
    {
        beginTest ("barStacked: totals add up, only the outermost segment rounds, hiding rescales to the visible totals");
        {
            const auto chart = barBuild<BarChart> (barProps (barLabels (2), ccList ({ ccSeries ("A", ccList ({ 3, 4 })), ccSeries ("B", ccList ({ 1, 2 })) }), "stacked"), 500);
            expect (chart->isStacked());
            const auto marks = chart->barMarks();
            expectEquals ((int) marks.size(), 4);
            const auto& a0 = marks[0];
            const auto& b0 = marks[1];
            expect (a0.series == 0 && b0.series == 1 && a0.row == 0 && b0.row == 0);
            expectWithinAbsoluteError (a0.rect.getX(), b0.rect.getX(), 0.01f, "one bar, one column");
            expectWithinAbsoluteError (b0.rect.getBottom(), a0.rect.getY(), 0.01f, "the second segment starts where the first ends");
            expectWithinAbsoluteError ((a0.rect.getHeight() + b0.rect.getHeight()) / (marks[2].rect.getHeight() + marks[3].rect.getHeight()), 4.0f / 6.0f, 0.001f, "heights follow the totals 4 and 6");
            expect (! a0.rounded && b0.rounded, "only the outer end rounds");

            const auto ticks = chart->yTicks();
            expect (ticks.back() >= 6.0, "the scale covers the biggest total");
            chart->toggleSeries (1);
            // BarChart.tsx:106 hands useYScale the visible keys only, so the biggest total is now 4 and the ticks shrink
            expect (chart->yTicks().back() < ticks.back() && chart->yTicks().back() >= 4.0, "toggling a series rescales to the visible totals");
            expectEquals ((int) chart->barMarks().size(), 2);
            expect (chart->barMarks()[0].rounded, "the lone segment rounds");
        }

        beginTest ("barNegative: bars cross the zero line, stacks split by sign");
        {
            const auto chart = barBuild<BarChart> (barProps (barLabels (3), ccList ({ ccSeries ("A", ccList ({ 5, -3, 0 })) })), 600);
            const auto marks = chart->barMarks();
            const auto zero = marks[0].rect.getBottom();
            expectWithinAbsoluteError (marks[1].rect.getY(), zero, 0.01f, "a negative bar hangs from the zero line");
            expect (marks[1].rect.getHeight() > 0.0f && marks[1].rounded, "and rounds its far end");
            expectEquals (marks[2].rect.getHeight(), 0.0f, "a zero is a zero-height bar");
            expect (chart->yTicks().front() < 0.0 && chart->yTicks().back() >= 5.0, "the axis spans both signs");

            const auto stack = barBuild<BarChart> (barProps (juce::var ("Q"), ccList ({ ccSeries ("A", ccList ({ 5 })), ccSeries ("B", ccList ({ -3 })), ccSeries ("C", ccList ({ 2 })) }), "stacked"), 600);
            const auto s = stack->barMarks();
            expectEquals ((int) s.size(), 3);
            expectWithinAbsoluteError (s[0].rect.getBottom(), s[1].rect.getY(), 0.01f, "A up and B down meet at zero");
            expectWithinAbsoluteError (s[2].rect.getBottom(), s[0].rect.getY(), 0.01f, "C stacks on A");
            expect (! s[0].rounded && s[1].rounded && s[2].rounded, "the outermost of each sign rounds");
            const auto ph = stack->plotBounds().getHeight();   // the niced domain is exactly [-3, 7]: 10 units over the plot
            expectWithinAbsoluteError (s[0].rect.getHeight(), 0.5f * ph, 0.05f, "A is 5 of 10");
            expectWithinAbsoluteError (s[1].rect.getHeight(), 0.3f * ph, 0.05f, "B is 3 of 10");
            expectWithinAbsoluteError (s[2].rect.getHeight(), 0.2f * ph, 0.05f, "C is 2 of 10");
            expectWithinAbsoluteError (s[2].rect.getY(), stack->plotBounds().getY(), 0.05f, "the top of the stack is the top of the domain");
        }
    }

    void tooltipAndHover()
    {
        beginTest ("barTooltip: one row per visible series, missing values say No data");
        {
            const auto chart = barBuild<BarChart> (barProps (barLabels (3), ccList ({ ccSeries ("Sales", ccList ({ 10, 2500, 3 })), ccSeries ("Costs", ccList ({ 1, 2 })) })), 600);
            const auto plot = chart->plotBounds();
            const auto step = plot.getWidth() / 3.0f;
            chart->hoverAt ({ plot.getX() + 1.5f * step, plot.getCentreY() });
            expectEquals (chart->hoverTarget().index, 1);
            const auto text = chart->tooltipText();
            expectEquals (text[0], juce::String ("Cat 1"));
            expect (text.size() >= 3 && text[1].contains ("Sales") && text[1].contains ("2,500"), "a row per series");
            expect (text[2].contains ("Costs") && text[2].contains ("2"), "second row");

            chart->hoverAt ({ plot.getX() + 2.5f * step, plot.getCentreY() });
            expect (chart->tooltipText()[2].contains ("No data"), "a missing value");

            chart->toggleSeries (1);
            chart->hoverAt ({ plot.getX() + 0.5f * step, plot.getCentreY() });
            expectEquals ((int) chart->tooltipText().size(), 2, "a hidden series has no row");

            chart->hoverAt ({ -5.0f, -5.0f });
            expect (! chart->hoverTarget().valid(), "off the plot is no hover");
        }

        beginTest ("barHover: the band is tinted at 0.04 of the ink");
        {
            const auto chart = barBuild<BarChart> (barProps (barLabels (3), ccList ({ ccSeries ("A", ccList ({ 1, 9, 1 })) })), 600);
            const auto plot = chart->plotBounds();
            const auto probe = juce::Point<int> ((int) (plot.getX() + 0.5f * plot.getWidth() / 3.0f), (int) plot.getY() + 2);
            const auto before = ccPaint (*chart).getPixelAt (probe.x, probe.y);
            chart->hoverAt ({ (float) probe.x, (float) probe.y });
            const auto after = ccPaint (*chart).getPixelAt (probe.x, probe.y);
            expect (before != after, "the hovered band is tinted");
        }
    }

    void emptyAndZero()
    {
        beginTest ("barEmpty: no labels, all zero and no series render without NaN");
        {
            const auto none = barBuild<BarChart> (barProps (juce::var (juce::Array<juce::var>()), juce::var (juce::Array<juce::var>())), 400);
            expect (none->showsEmptyState());
            expectEquals (none->getHeight(), 296, "the empty state keeps the chart height");
            expect (none->barMarks().empty());
            const auto img = ccPaint (*none);
            expect (barInk (img, none->getLocalBounds(), theme::themeOf (*none).panel) > 20, "it says no data available: " + juce::String (barInk (img, none->getLocalBounds(), theme::themeOf (*none).panel)));

            const auto zero = barBuild<BarChart> (barProps (barLabels (3), ccList ({ ccSeries ("A", ccList ({ 0, 0, 0 })), ccSeries ("B", ccList ({ 0, 0, 0 })) })), 400);
            const auto ticks = zero->yTicks();
            expect (ticks.size() >= 2, "an all-zero domain still has ticks");

            for (auto t : ticks)
                expect (std::isfinite (t), "finite ticks");

            const auto marks = zero->barMarks();
            expectEquals ((int) marks.size(), 6);

            for (const auto& m : marks)
                expect (barFinite (m.rect) && m.rect.getHeight() == 0.0f, "finite, flat bars");

            expect (barFinite (zero->plotBounds()));
            expect (barInk (ccPaint (*zero), zero->getLocalBounds(), theme::themeOf (*zero).panel) > 50, "axes and legend still draw");

            const auto bare = barBuild<BarChart> (barProps (barLabels (3), juce::var (juce::Array<juce::var>())), 400);
            expect (bare->barMarks().empty() && bare->yTicks().size() >= 2, "labels with no series: axes, no bars");
            expect (barInk (ccPaint (*bare), bare->getLocalBounds(), theme::themeOf (*bare).panel) > 50);

            const auto flat = barBuild<HorizontalBarChart> (barProps (barLabels (2), ccList ({ ccSeries ("A", ccList ({ 0, 0 })) })), 400);
            const auto rows = flat->rows();
            expect (barFinite (rows.body) && std::isfinite (rows.groupHeight) && std::isfinite (rows.maxScroll));

            for (const auto& m : flat->barMarks())
                expect (barFinite (m.rect), "horizontal: finite flat bars");

            expect (barInk (ccPaint (*flat), flat->getLocalBounds(), theme::themeOf (*flat).panel) > 50);

            const auto nothing = barBuild<HorizontalBarChart> (barProps (juce::var (juce::Array<juce::var>()), juce::var (juce::Array<juce::var>())), 400);
            expect (nothing->showsEmptyState() && nothing->barMarks().empty());
            expect (barInk (ccPaint (*nothing), nothing->getLocalBounds(), theme::themeOf (*nothing).panel) > 20);
        }
    }

    //==================================================================================================================
    void horizontalGeometry()
    {
        beginTest ("horizontalBar: group heights 73 / 47, a single row floors at 80, bars 16 px, 26 px apart");
        for (auto width : { 600, 320 })
        {
            const auto one = barBuild<HorizontalBarChart> (barProps (barLabels (1), ccList ({ ccSeries ("A", ccList ({ 4 })), ccSeries ("B", ccList ({ 8 })) })), width);
            const auto r1 = one->rows();
            expectWithinAbsoluteError (r1.groupHeight, 2 * (16.0f + 10.0f) - 10.0f + 15.0f + 16.0f, 0.001f, "grouped: n * (16 + 10) - 10 + label + 16");
            expectWithinAbsoluteError (r1.contentHeight, 80.0f, 0.001f, "one row is at least 80");
            expectWithinAbsoluteError (r1.axis.getHeight(), 40.0f, 0.001f, "the value axis band");
            expectWithinAbsoluteError (one->barMarks()[0].rect.getY(), r1.body.getY() + r1.topPad + 15.0f, 0.001f, "the row top is topPad (no centring in the 80 floor, research 5.3)");
            expectWithinAbsoluteError (r1.body.getBottom(), r1.axis.getY(), 0.001f);
            expectWithinAbsoluteError (r1.body.getHeight() + r1.axis.getHeight(), (float) ChartFrame::defaultHeight, 0.001f, "body plus axis is the chart height");

            const auto marks = one->barMarks();
            expectEquals ((int) marks.size(), 2);
            expectWithinAbsoluteError (marks[0].rect.getHeight(), 16.0f, 0.001f);
            expectWithinAbsoluteError (marks[1].rect.getY() - marks[0].rect.getY(), 26.0f, 0.001f, "bar height plus gap");
            expectWithinAbsoluteError (marks[1].rect.getWidth() / marks[0].rect.getWidth(), 2.0f, 0.001f, "width follows the value");
            expectWithinAbsoluteError (marks[0].rect.getX(), marks[1].rect.getX(), 0.01f, "from the same zero");

            const auto stacked = barBuild<HorizontalBarChart> (barProps (barLabels (3), ccList ({ ccSeries ("A", barValues (3)), ccSeries ("B", barValues (3)) }), "stacked"), width);
            const auto rs = stacked->rows();
            expectWithinAbsoluteError (rs.groupHeight, 16.0f + 15.0f + 16.0f, 0.001f, "stacked: 16 + label + 16");
            expectWithinAbsoluteError (rs.contentHeight, 3.0f * rs.groupHeight, 0.001f);
            expectWithinAbsoluteError (rs.topPad, (rs.body.getHeight() - rs.contentHeight) / 2.0f, 0.001f, "short content is centred");
            expectEquals (rs.maxScroll, 0.0f);

            const auto sm = stacked->barMarks();
            expectEquals ((int) sm.size(), 6);
            expectWithinAbsoluteError (sm[0].rect.getRight(), sm[1].rect.getX(), 0.01f, "stacked segments meet");
            expectWithinAbsoluteError (sm[0].rect.getY(), sm[1].rect.getY(), 0.001f, "one bar, one row");
            expect (! sm[0].rounded && sm[1].rounded, "the outer end rounds");
        }

        beginTest ("horizontalBar: hiding a series shrinks the group and rescales (visible series only, R-C13)");
        {
            const auto chart = barBuild<HorizontalBarChart> (barProps (barLabels (3), ccList ({ ccSeries ("A", barValues (3)), ccSeries ("B", barValues (3, 2.0)) })), 600);
            const auto before = chart->rows();
            const auto first = chart->barMarks();
            chart->toggleSeries (1);
            const auto after = chart->rows();
            expect (after.groupHeight < before.groupHeight, "the group height counts the visible series only");
            expectEquals (after.groupHeight, 16.0f + 15.0f + 16.0f, "one series: bar 16, label 15, padding 16");
            const auto kept = chart->barMarks();
            expectEquals ((int) kept.size(), 3);
            expect (kept[0].rect.getWidth() > first[0].rect.getWidth(), "the value scale now ends at A's own maximum");
        }

        beginTest ("horizontalBar: hiding a series pulls a scrolled-to-the-end offset back inside the shorter content");
        {
            const auto chart = barBuild<HorizontalBarChart> (barProps (barLabels (12), ccList ({ ccSeries ("A", barValues (12)), ccSeries ("B", barValues (12, 2.0)) })), 320);
            chart->scrollRows (100);
            expectEquals (chart->scrollOffset(), chart->rows().maxScroll);
            const auto tall = chart->rows().maxScroll;
            chart->toggleSeries (1);
            expect (chart->rows().maxScroll < tall, "less content to scroll");
            expectEquals (chart->scrollOffset(), chart->rows().maxScroll, "the offset follows the new limit");

            chart->toggleSeries (1);   // showing it again: the stored offset is clamped on read, so the position is valid, never past the end
            expectEquals (chart->rows().maxScroll, tall, "the content is as tall as before");
            expect (chart->scrollOffset() >= 0.0f && chart->scrollOffset() <= chart->rows().maxScroll, "the offset is inside the content");
            expectEquals (chart->scrollOffset(), tall, "and it is the end it was scrolled to");
        }

        beginTest ("horizontalBar: negatives run left of the zero line, label above, every geometry finite at 12 rows");
        {
            const auto chart = barBuild<HorizontalBarChart> (barProps (barLabels (3), ccList ({ ccSeries ("A", ccList ({ 6, -2, 0 })) })), 320);
            const auto marks = chart->barMarks();
            expectEquals ((int) marks.size(), 3);
            expectWithinAbsoluteError (marks[1].rect.getRight(), marks[0].rect.getX(), 0.01f, "the negative bar ends at the zero line");
            expect (marks[1].rect.getWidth() > 0.0f && marks[1].rounded);
            expectEquals (marks[2].rect.getWidth(), 0.0f);

            const auto rows = chart->rows();
            expect (marks[0].rect.getY() >= rows.body.getY() + rows.topPad + 15.0f - 0.01f, "the label row is above the bar");

            const auto twelve = barBuild<HorizontalBarChart> (barProps (barLabels (12), ccList ({ ccSeries ("A", barValues (12)) })), 320);

            for (const auto& m : twelve->barMarks())
                expect (barFinite (m.rect));
        }

        beginTest ("horizontalBar: the tooltip lists every visible series");
        {
            const auto chart = barBuild<HorizontalBarChart> (barProps (barLabels (3), ccList ({ ccSeries ("Sales", ccList ({ 10, 20, 30 })), ccSeries ("Costs", ccList ({ 1, 2, 3 })) })), 600);
            const auto rows = chart->rows();
            const auto marks = chart->barMarks();
            chart->hoverAt (marks[2].rect.getCentre());   // row 1, series 0
            expectEquals (chart->hoverTarget().index, 1);
            const auto text = chart->tooltipText();
            expectEquals (text[0], juce::String ("Cat 1"));
            expect (text.size() >= 3 && text[1].contains ("Sales") && text[1].contains ("20") && text[2].contains ("Costs"));
            chart->hoverAt ({ rows.axis.getCentreX(), rows.axis.getCentreY() });
            expect (! chart->hoverTarget().valid(), "the axis band is not a row");
        }
    }

    void horizontalStackedAndScroll()
    {
        beginTest ("horizontalBar: twelve rows overflow the body and scroll one row at a time, clamped");
        {
            const auto chart = barBuild<HorizontalBarChart> (barProps (barLabels (12), ccList ({ ccSeries ("A", barValues (12)) })), 600);
            const auto rows = chart->rows();
            expectWithinAbsoluteError (rows.contentHeight, 12.0f * rows.groupHeight, 0.001f);
            expectWithinAbsoluteError (rows.topPad, 10.0f, 0.001f, "overflowing content has 10 px of padding");
            expectWithinAbsoluteError (rows.maxScroll, rows.contentHeight + 20.0f - rows.body.getHeight(), 0.001f);
            expect (rows.maxScroll > 0.0f);

            const auto first = chart->barMarks()[0].rect.getY();
            chart->scrollBy (rows.groupHeight * 0.4f);
            expectEquals (chart->scrollOffset(), 0.0f, "less than half a row snaps back");
            chart->scrollBy (rows.groupHeight * 0.6f);
            expectWithinAbsoluteError (chart->scrollOffset(), rows.groupHeight, 0.001f, "more than half a row snaps to the next row");
            expectWithinAbsoluteError (chart->barMarks()[0].rect.getY(), first - rows.groupHeight, 0.001f, "marks follow the scroll");
            chart->scrollBy (1.0e6f);
            expectWithinAbsoluteError (chart->scrollOffset(), rows.maxScroll, 0.001f, "clamped at the end");
            chart->scrollBy (-1.0e6f);
            expectEquals (chart->scrollOffset(), 0.0f);

            const auto source = juce::Desktop::getInstance().getMainMouseSource();
            const juce::MouseEvent e (source, { 10.0f, 10.0f }, juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, chart.get(), chart.get(),
                                      juce::Time::getCurrentTime(), { 10.0f, 10.0f }, juce::Time::getCurrentTime(), 1, false);
            chart->mouseWheelMove (e, { 0.0f, -0.05f, false, false, false });   // a small smooth-scroll step still moves one row
            expectWithinAbsoluteError (chart->scrollOffset(), rows.groupHeight, 0.001f, "one wheel step is one row");
            chart->mouseWheelMove (e, { 0.0f, 0.05f, false, false, false });
            expectEquals (chart->scrollOffset(), 0.0f, "and back");

            chart->scrollBy (rows.maxScroll);
            chart->update ({ barProps (barLabels (2), ccList ({ ccSeries ("A", barValues (2)) })), {} }, RenderContext {});
            expectEquals (chart->scrollOffset(), 0.0f, "new, shorter data clamps the offset");
        }

        beginTest ("horizontalBar wheel: a zero delta never scrolls; smooth deltas accumulate to a threshold; one notch is one row; a step from the clamped end lands on a row boundary");
        {
            const auto source = juce::Desktop::getInstance().getMainMouseSource();
            auto wheel = [&] (HorizontalBarChart& c, float dx, float dy, bool smooth)
            {
                const juce::MouseEvent e (source, { 10.0f, 10.0f }, juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c,
                                          juce::Time::getCurrentTime(), { 10.0f, 10.0f }, juce::Time::getCurrentTime(), 1, false);
                c.mouseWheelMove (e, { dx, dy, false, smooth, false });
            };

            const auto chart = barBuild<HorizontalBarChart> (barProps (barLabels (12), ccList ({ ccSeries ("A", barValues (12)) })), 600);
            const auto gh = chart->rows().groupHeight;

            wheel (*chart, 0.0f, 0.0f, true);
            wheel (*chart, 3.0f, 0.0f, false);
            expectEquals (chart->scrollOffset(), 0.0f, "a horizontal-only swipe does not scroll");
            chart->scrollBy (2.0f * gh);
            wheel (*chart, 0.0f, 0.0f, false);
            expectWithinAbsoluteError (chart->scrollOffset(), 2.0f * gh, 0.001f, "and does not scroll back either");
            chart->scrollBy (-1.0e6f);

            for (int i = 0; i < 8; ++i)
                wheel (*chart, 0.0f, -0.06f, true);   // 0.48 in all: under the 0.5 threshold

            expectEquals (chart->scrollOffset(), 0.0f, "small smooth deltas under the threshold do not move");
            wheel (*chart, 0.0f, -0.06f, true);       // 0.54: crosses it
            expectWithinAbsoluteError (chart->scrollOffset(), gh, 0.001f, "crossing the threshold moves one row");
            wheel (*chart, 0.0f, -0.06f, true);
            expectWithinAbsoluteError (chart->scrollOffset(), gh, 0.001f, "and the count starts again");

            chart->scrollBy (-1.0e6f);
            wheel (*chart, 0.0f, -1.0f, false);
            expectWithinAbsoluteError (chart->scrollOffset(), gh, 0.001f, "a discrete notch is one row");
            wheel (*chart, 0.0f, 1.0f, false);
            expectEquals (chart->scrollOffset(), 0.0f, "and the other way");

            // four series: a row is 125 px and maxScroll is 10 rows plus 14 px, so the clamped end is not on a boundary
            const auto tall = barBuild<HorizontalBarChart> (barProps (barLabels (12), ccList ({ ccSeries ("A", barValues (12)), ccSeries ("B", barValues (12)),
                                                                                                 ccSeries ("C", barValues (12)), ccSeries ("D", barValues (12)) })), 600);
            const auto tr = tall->rows();
            tall->scrollBy (1.0e6f);
            expectWithinAbsoluteError (tall->scrollOffset(), tr.maxScroll, 0.001f);
            expect (std::fmod (tr.maxScroll, tr.groupHeight) > 1.0f, "the clamped end is between two rows");
            wheel (*tall, 0.0f, 1.0f, false);
            expectWithinAbsoluteError (tall->scrollOffset(), std::floor (tr.maxScroll / tr.groupHeight) * tr.groupHeight, 0.001f, "a step up from the clamped end lands on the previous boundary");
            wheel (*tall, 0.0f, -1.0f, false);
            expectWithinAbsoluteError (tall->scrollOffset(), tr.maxScroll, 0.001f, "and a step down clamps back to the end");
        }

        beginTest ("horizontalBar wheel: only events the chart does not use reach the parent; the partial count is cleared by new data and by a resize");
        {
            struct WheelParent final : juce::Component
            {
                void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override  { ++received; }
                int received = 0;
            };

            const auto source = juce::Desktop::getInstance().getMainMouseSource();
            auto wheel = [&] (juce::Component& c, float dy, bool smooth, float dx = 0.0f)
            {
                const juce::MouseEvent e (source, { 10.0f, 10.0f }, juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c,
                                          juce::Time::getCurrentTime(), { 10.0f, 10.0f }, juce::Time::getCurrentTime(), 1, false);
                c.mouseWheelMove (e, { dx, dy, false, smooth, false });
            };

            const auto chart = barBuild<HorizontalBarChart> (barProps (barLabels (12), ccList ({ ccSeries ("A", barValues (12)) })), 600);
            WheelParent parent;
            parent.setSize (700, 700);
            parent.addAndMakeVisible (chart.get());
            const auto gh = chart->rows().groupHeight;

            for (int i = 0; i < 8; ++i)
                wheel (*chart, -0.06f, true);   // 0.48 in all: under the threshold, but the chart is using them

            expectEquals (parent.received, 0, "sub-threshold smooth deltas are not forwarded while the chart can scroll that way");
            wheel (*chart, -0.06f, true);
            expectWithinAbsoluteError (chart->scrollOffset(), gh, 0.001f);
            expectEquals (parent.received, 0, "nor is the event that crosses the threshold");

            chart->scrollBy (-1.0e6f);
            wheel (*chart, 1.0f, false);
            expectEquals (parent.received, 1, "a step up blocked at the top goes to the parent");
            wheel (*chart, 0.04f, true);
            expectEquals (parent.received, 2, "so does a smooth one");
            chart->scrollBy (1.0e6f);
            wheel (*chart, -1.0f, false);
            expectEquals (parent.received, 3, "a step down blocked at the bottom goes to the parent");

            chart->scrollBy (-1.0e6f);
            wheel (*chart, 0.0f, true);
            wheel (*chart, 0.0f, false, 2.0f);
            expectEquals (parent.received, 5, "a zero delta goes to the parent");

            const auto still = barBuild<HorizontalBarChart> (barProps (barLabels (2), ccList ({ ccSeries ("A", barValues (2)) })), 600);
            parent.addAndMakeVisible (still.get());
            wheel (*still, -0.06f, true);
            wheel (*still, -1.0f, false);
            expectEquals (parent.received, 7, "a chart with nothing to scroll forwards everything");

            // the partial sum belongs to the content and the size it was gathered on
            chart->scrollBy (-1.0e6f);
            for (int i = 0; i < 6; ++i)
                wheel (*chart, -0.06f, true);   // 0.36

            chart->update ({ barProps (barLabels (12), ccList ({ ccSeries ("A", barValues (12, 2.0)) })), {} }, RenderContext {});
            for (int i = 0; i < 3; ++i)
                wheel (*chart, -0.06f, true);   // 0.18 more: 0.54 if the old sum had survived

            expectEquals (chart->scrollOffset(), 0.0f, "new data clears the partial sum");

            for (int i = 0; i < 5; ++i)
                wheel (*chart, -0.06f, true);   // 0.18 + 0.30 = 0.48: still under the threshold

            chart->setSize (500, chart->getHeight());
            for (int i = 0; i < 3; ++i)
                wheel (*chart, -0.06f, true);

            expectEquals (chart->scrollOffset(), 0.0f, "a resize clears it too");

            parent.removeAllChildren();
        }
    }

    //==================================================================================================================
    void paintedLines()
    {
        beginTest ("barInternalLine: a 1 px line inside tall bars, none in short ones");
        {
            const auto chart = barBuild<BarChart> (barProps (barLabels (2), ccList ({ ccSeries ("A", ccList ({ 100, 3 })) })), 600);
            const auto img = ccPaint (*chart);
            const auto marks = chart->barMarks();
            const auto& tall = marks[0].rect;
            const auto cx = (int) tall.getCentreX();
            const auto y = (int) tall.getCentreY();
            expect (tall.getHeight() >= 12.0f);
            expect (img.getPixelAt (cx, y) != img.getPixelAt (cx + 5, y), "the line stands out from the bar");
            const auto& tiny = marks[1].rect;
            expect (tiny.getHeight() < 8.0f);
            expect (img.getPixelAt ((int) tiny.getCentreX(), (int) tiny.getCentreY()) == img.getPixelAt ((int) tiny.getCentreX() + 5, (int) tiny.getCentreY()), "no line in a short bar");
        }

        beginTest ("barInternalLine: lighter than the bar in the light and dark themes (white at 0.3, not the panel colour)");
        for (auto which : { theme::Theme::light, theme::Theme::dark })
        {
            theme::OpenUILookAndFeel look (which);
            const auto chart = barBuild<BarChart> (barProps (barLabels (1), ccList ({ ccSeries ("A", ccList ({ 100 })) })), 400);
            chart->setLookAndFeel (&look);
            const auto img = ccPaint (*chart);
            const auto r = chart->barMarks()[0].rect;
            const auto y = (int) r.getCentreY();
            expect (img.getPixelAt ((int) r.getCentreX(), y).getBrightness() > img.getPixelAt ((int) r.getCentreX() + 4, y).getBrightness(), "the line lightens the bar");
            chart->setLookAndFeel (nullptr);
        }

        beginTest ("barColours: one chart repaints in the colours of whichever theme is switched in, never a cached one");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light), dark (theme::Theme::dark);
            const auto chart = barBuild<BarChart> (barProps (barLabels (1), ccList ({ ccSeries ("A", ccList ({ 50 })) })), 400);
            juce::Array<juce::Colour> seen;

            for (auto* look : { &light, &dark, &light })
            {
                chart->setLookAndFeel (look);
                const auto img = ccPaint (*chart);
                const auto r = chart->barMarks()[0].rect;
                const auto at = img.getPixelAt ((int) r.getCentreX() + 4, (int) (r.getBottom() - 3.0f));
                expect (ccNear (at, chart->seriesColour (0), 24), "the bar wears series colour 0 of the theme now in force");
                seen.add (at);
            }

            expect (! ccNear (seen[0], seen[1], 4), "light and dark differ");
            expect (ccNear (seen[0], seen[2], 4), "switching back restores the first colours");
            chart->setLookAndFeel (nullptr);
        }
    }

    void registered()
    {
        beginTest ("barRegistered: BarChart, HorizontalBarChart and Series are standard components with a slot");
        {
            render::ComponentRegistry registry;
            render::registerStandardComponents (registry);
            const auto spec = registry.librarySpec();
            const auto* bar = registry.find ("BarChart", spec);
            const auto* hor = registry.find ("HorizontalBarChart", spec);
            const auto* series = registry.find ("Series", spec);
            expect (bar != nullptr && hor != nullptr && series != nullptr, "all three are registered against the vendored schema");

            if (bar == nullptr || hor == nullptr || series == nullptr)
                return;

            expect (bar->slots.contains ("series") && hor->slots.contains ("series") && series->slots.isEmpty());
            auto part = series->create();
            expectEquals (part->getPreferredHeight (400), 0, "a Series takes no height");
            expect (dynamic_cast<BarChart*> (bar->create().get()) != nullptr && dynamic_cast<HorizontalBarChart*> (hor->create().get()) != nullptr);
        }

        beginTest ("barPanel: Series statements land after the chart and are re-read in place by the same chart");
        {
            auto registry = formtest::fmRegistry();
            formtest::FmTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (600, 600);
            panel.push ("root = BarChart([\"A\", \"B\"], [s1, s2], \"stacked\")\n");
            panel.flushForTesting();
            auto* chart = dynamic_cast<BarChart*> (panel.reconciler().find ("root"));
            expect (chart != nullptr, "root is a BarChart");

            if (chart == nullptr)
                return;

            panel.push ("s1 = Series(\"S1\", [1, 2])\ns2 = Series(\"S2\", [3, 4])\n");
            panel.end();
            panel.flushForTesting();
            expect (dynamic_cast<BarChart*> (panel.reconciler().find ("root")) == chart, "the chart instance is kept as the series land");
            expectEquals (chart->chartData().rows(), 2);
            expectEquals (chart->chartData().seriesCount(), 2, "both series are read once they land");
            expect (chart->isStacked());
            expectEquals ((int) chart->barMarks().size(), 4);
            expectEquals (chart->getNumChildComponents(), 2, "the two Series parts are mounted");

            for (auto* c : chart->getChildren())
                expect (! c->isVisible(), "a Series part draws nothing");

            chart->toggleSeries (1);
            const auto plot = chart->plotBounds();
            chart->hoverAt ({ plot.getX() + plot.getWidth() * 0.75f, plot.getCentreY() });
            expectEquals (chart->hoverTarget().index, 1);
            expect (chart->chartData().values[0][1].value_or (-1.0) == 2.0);

            panel.beginPatch();
            panel.pushPatch ("s1 = Series(\"S1\", [5, 6])\n");
            panel.endPatch();
            panel.flushForTesting();
            expect (dynamic_cast<BarChart*> (panel.reconciler().find ("root")) == chart, "an edit keeps the same chart");
            expectEquals (chart->chartData().seriesCount(), 2);
            expect (chart->chartData().values[0][0].value_or (-1.0) == 5.0 && chart->chartData().values[0][1].value_or (-1.0) == 6.0, "the edited values are read");
            expect (chart->isHidden (1), "the hidden series stays hidden");
            expectEquals (chart->hoverTarget().index, 1, "and so does the hover");
            expectEquals (chart->getNumChildComponents(), 2);
            expectEquals ((int) panel.diagnostics().size(), 0);
        }
    }

    void cleanups()
    {
        beginTest ("lookAndFeelChanged re-asks at the width in force, not the last probe (1.2 re-review)");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light), contrast (theme::Theme::highContrast);
            CoreTestChart c;
            c.setLookAndFeel (&light);
            c.setData (ccData (4));
            c.setBounds (0, 0, 1000, c.getPreferredHeight (1000));
            const auto fit = c.legendEntryBounds (3).getRight() + 1;
            c.setSize (fit, c.getPreferredHeight (fit));
            c.getPreferredHeight (1000);   // a parent probing at another width than it sizes at

            int told = 0;
            c.onPreferredSizeChanged = [&] { ++told; };
            c.setLookAndFeel (&contrast);
            expect (told > 0, "the wrap at the real width tells the parent");
            c.onPreferredSizeChanged = nullptr;
            c.setLookAndFeel (nullptr);
        }
    }
};

static BarChartTests barChartTests;
