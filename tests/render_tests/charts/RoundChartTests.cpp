#include "ChartTestSupport.h"
#include "../FormTestHarness.h"

#include <openui_juce/components/charts/RoundCharts.h>

#include <cmath>

// Milestone 5, Track 1, task 1.5 (MOO-949): RadarChart, PieChart, RadialChart, SingleStackedBarChart and Slice against the
// reference source (@openuidev/react-ui Charts/) and docs/plans/m5-rulings-charts.md R-C19 onwards. Every number below is
// worked out here from the reference's formulas (not read back from the chart): the sizes from the orchestrators, the
// angles from d3-shape's pie, the hit points from polar coordinates around the centre the chart reports. Charts are built
// straight from their props and painted into a juce::Image; the Panel tests stream a program. No test opens a window.
namespace
{
    constexpr double rcPi = 3.14159265358979323846;

    juce::var rcStrings (std::initializer_list<const char*> items)
    {
        juce::Array<juce::var> a;

        for (auto* s : items)
            a.add (juce::String (s));

        return a;
    }

    juce::var rcNumbers (std::initializer_list<double> items)
    {
        juce::Array<juce::var> a;

        for (auto v : items)
            a.add (v);

        return a;
    }

    juce::var rcSlice (const juce::String& label, juce::var value)
    {
        auto* c = new lang::ComponentValue ("Slice", label);
        c->setProperty ("category", label);
        c->setProperty ("value", value);
        return juce::var (c);
    }

    juce::var rcProps (juce::var labels, juce::var values, const juce::String& variant = {}, const juce::String& appearance = {})
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("labels", labels);
        o->setProperty ("values", values);

        if (variant.isNotEmpty())
            o->setProperty ("variant", variant);

        if (appearance.isNotEmpty())
            o->setProperty ("appearance", appearance);

        return juce::var (o);
    }

    template <typename Chart>
    std::unique_ptr<Chart> rcBuild (const juce::var& props, int width)
    {
        auto chart = std::make_unique<Chart>();
        chart->update ({ props, {} }, RenderContext {});
        chart->setSize (width, chart->getPreferredHeight (width));
        return chart;
    }

    /** The point `radius` from `centre` at `degrees` clockwise from 12 o'clock (d3's angle convention). */
    juce::Point<float> rcAt (juce::Point<float> centre, double radius, double degrees)
    {
        const auto a = degrees * rcPi / 180.0;
        return { centre.x + (float) (radius * std::sin (a)), centre.y - (float) (radius * std::cos (a)) };
    }

    double rcDistance (juce::Colour a, juce::Colour b)
    {
        return std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue());
    }

    /** How far the strongest pixel in the 1 px probes differs from `ground`. */
    double rcStrength (const juce::Image& img, const std::vector<juce::Point<int>>& probes, juce::Colour ground)
    {
        double best = 0.0;

        for (auto q : probes)
            best = std::max (best, rcDistance (img.getPixelAt (q.x, q.y), ground));

        return best;
    }

    float rcTextWidth (const juce::String& s)  { return juce::GlyphArrangement::getStringWidth (chartLabelFont(), s); }
}

class RoundChartTests final : public juce::UnitTest
{
public:
    RoundChartTests() : juce::UnitTest ("Round charts", "render") {}

    void runTest() override
    {
        pieGeometry();
        pieHits();
        pieData();
        pieTheme();
        radialChart();
        singleBar();
        radarGeometry();
        radarLabels();
        radarSeries();
        radarTheme();
        registered();
    }

private:
    //==================================================================================================================
    void pieGeometry()
    {
        beginTest ("pie: the size is max (150, min (500, width, height)), the radius 0.45 of it, centred in the chart area (PieChart.tsx:97)");
        {
            // 600 wide puts the stacked legend beside the chart (from 400), so the chart is (600 - 20) / 2 = 290 wide; its height is 296
            const auto wide = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B" }), rcNumbers ({ 2, 1 })), 600);
            auto g = wide->geometry();
            expectWithinAbsoluteError (g.size, 290.0f, 0.01f);
            expectWithinAbsoluteError (g.outer, 0.45f * 290.0f, 0.01f);
            expectWithinAbsoluteError (g.inner, 0.0f, 0.01f, "a pie has no hole");
            expectWithinAbsoluteError (g.centre.x, 145.0f, 0.01f);
            expectWithinAbsoluteError (g.centre.y, 148.0f, 0.01f);

            const auto narrow = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B" }), rcNumbers ({ 2, 1 })), 320);   // legend below: the chart is 320 wide
            g = narrow->geometry();
            expectWithinAbsoluteError (g.size, 296.0f, 0.01f, "the height (296) is the smaller side");
            expectWithinAbsoluteError (g.outer, 0.45f * 296.0f, 0.01f);
            expectWithinAbsoluteError (g.centre.x, 160.0f, 0.01f);

            const auto tiny = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B" }), rcNumbers ({ 2, 1 })), 100);
            expectWithinAbsoluteError (tiny->geometry().size, 150.0f, 0.01f, "never under 150");
        }

        beginTest ("pie: a donut band runs from 0.9 to 1.0 of the radius, the hole is 0.28 of the band's inner radius (PieChart.tsx:23-25, 98-99)");
        {
            const auto chart = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B" }), rcNumbers ({ 2, 1 }), "donut"), 600);
            const auto g = chart->geometry();
            expect (chart->isDonut());
            expectWithinAbsoluteError (g.outer, 130.5f, 0.01f);
            expectWithinAbsoluteError (g.inner, 130.5f * 0.9f, 0.01f);
            expectWithinAbsoluteError (g.hole, 130.5f * 0.9f * 0.28f, 0.01f);
            expect (! chart->trackPath (0).isEmpty(), "the donut has a track under each wedge");
        }

        beginTest ("pie: semicircular is the top half, its svg is size / 2 + 10 tall with the centre 10 px above the bottom (useCategoricalChartOrchestrator.ts:90-98)");
        {
            const auto chart = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B" }), rcNumbers ({ 3, 1 }), "pie", "semiCircular"), 600);
            const auto g = chart->geometry();
            expect (chart->isSemiCircular());
            expectWithinAbsoluteError (g.size, 290.0f, 0.01f, "min (500, 290, 2 * 296)");
            // svg height 290 / 2 + 10 = 155, centred in the 296 high chart area: top 70.5, centre at its bottom less 10
            expectWithinAbsoluteError (g.centre.y, 70.5f + 155.0f - 10.0f, 0.01f);

            // 3 and 1 share -90 to 90 degrees: the first slice is 3/4 of it, ending at 45 degrees
            const auto at = [&] (double degrees) { return rcAt (g.centre, 0.6 * g.outer, degrees); };
            expect (chart->slicePath (0).contains (at (-45.0).x, at (-45.0).y), "-45 degrees is in the 3");
            expect (chart->slicePath (1).contains (at (70.0).x, at (70.0).y), "70 degrees is in the 1");
            expect (! chart->slicePath (0).contains (at (180.0).x, at (180.0).y) && ! chart->slicePath (1).contains (at (180.0).x, at (180.0).y), "nothing below the centre");
        }
    }

    //==================================================================================================================
    void pieHits()
    {
        beginTest ("pie: slices run clockwise from 12 o'clock, largest first; each is hit at its own angle (d3 pie, sort descending)");
        {
            const auto chart = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B", "C", "D" }), rcNumbers ({ 4, 3, 2, 1 })), 600);
            const auto c = chart->geometry().centre;
            const auto outer = chart->geometry().outer;
            // shares .4 .3 .2 .1 of 360 degrees: 0-144, 144-252, 252-324, 324-360, so the middles are 72, 198, 288 and 342
            const double middles[] { 72.0, 198.0, 288.0, 342.0 };

            for (int i = 0; i < 4; ++i)
            {
                const auto p = rcAt (c, 0.6 * outer, middles[i]);
                chart->hoverAt (p);
                expectEquals (chart->hoverTarget().index, i, "hover at " + juce::String (middles[i]) + " degrees");
                expect (chart->hitPath (i).contains (p.x, p.y), "the hit path of " + juce::String (i) + " holds it");
            }

            chart->hoverAt (rcAt (c, outer + 3.0, 72.0));
            expect (! chart->hoverTarget().valid(), "outside the circle there is nothing");
            expect (chart->tooltipText().empty());
        }

        beginTest ("pie: the hovered slice lifts 8 px along its bisector and the others dim to 0.4 (PieSlices.tsx:12, 22-25; polarUtils.ts:18-29)");
        {
            const auto chart = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B", "C", "D" }), rcNumbers ({ 4, 3, 2, 1 })), 600);
            const auto c = chart->geometry().centre;
            expectWithinAbsoluteError (chart->liftOf (0).x, 0.0f, 0.001f);
            expectEquals (chart->opacityOf (1), 1.0f);

            chart->hoverAt (rcAt (c, 0.6 * chart->geometry().outer, 72.0));
            expectWithinAbsoluteError (chart->liftOf (0).x, (float) (8.0 * std::sin (72.0 * rcPi / 180.0)), 0.001f);
            expectWithinAbsoluteError (chart->liftOf (0).y, (float) (-8.0 * std::cos (72.0 * rcPi / 180.0)), 0.001f);
            expectWithinAbsoluteError (chart->liftOf (1).x, 0.0f, 0.001f, "the others stay");
            expectEquals (chart->opacityOf (0), 1.0f);
            expectEquals (chart->opacityOf (1), 0.4f);
            expect (chart->tooltipText() == std::vector<juce::String> { "A", "A 4" }, "one row: the label and the value");

            const auto hit = chart->hitPath (0).getBounds(), wedge = chart->slicePath (0).getBounds();
            expect (std::abs (hit.getX() - wedge.getX()) < 0.01f && std::abs (hit.getY() - wedge.getY()) < 0.01f, "the hit area is the un-lifted wedge: it does not move with the lift");

            // pixels: with slice 0 hovered, slice 1 is its colour at 0.4 over the ground
            const auto ground = theme::themeOf (*chart).panel;
            const auto img = ccPaint (*chart);
            const auto q = rcAt (c, 0.6 * chart->geometry().outer, 198.0);
            const auto want = ground.interpolatedWith (chart->seriesColour (1), 0.4f);
            expect (rcDistance (img.getPixelAt ((int) q.x, (int) q.y), want) <= 12.0, "a dimmed slice is its colour at 0.4 opacity");
            chart->clearHover();
            expect (rcDistance (ccPaint (*chart).getPixelAt ((int) q.x, (int) q.y), chart->seriesColour (1)) <= 12.0, "and the full colour again with no hover");
        }

        beginTest ("pie: a donut is hit from the hole out, not in the hole; the track is under the band");
        {
            const auto chart = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B", "C", "D" }), rcNumbers ({ 4, 3, 2, 1 }), "donut"), 600);
            const auto g = chart->geometry();
            chart->hoverAt (rcAt (g.centre, 0.5 * g.outer, 72.0));   // between the hole (0.252 of the outer) and the band (0.9)
            expectEquals (chart->hoverTarget().index, 0, "the track area counts");
            chart->hoverAt (rcAt (g.centre, 0.5 * g.hole, 72.0));
            expect (! chart->hoverTarget().valid(), "the hole does not");
            expect (! chart->slicePath (0).contains (rcAt (g.centre, 0.5 * g.outer, 72.0).x, rcAt (g.centre, 0.5 * g.outer, 72.0).y), "the visible band is only the outer 10 percent");
            expect (chart->slicePath (0).contains (rcAt (g.centre, 0.95 * g.outer, 72.0).x, rcAt (g.centre, 0.95 * g.outer, 72.0).y));
        }
    }

    //==================================================================================================================
    void pieData()
    {
        beginTest ("pie: equal values keep their written order, hiding by label re-spreads the rest and percentages are over the visible set");
        {
            const auto stable = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B", "C", "D" }), rcNumbers ({ 2, 5, 2, 5 })), 600);
            expectEquals (stable->slices()[0].label, juce::String ("B"));
            expectEquals (stable->slices()[1].label, juce::String ("D"));
            expectEquals (stable->slices()[2].label, juce::String ("A"));
            expectEquals (stable->slices()[3].label, juce::String ("C"));

            const auto chart = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B", "C", "D" }), rcNumbers ({ 4, 3, 2, 1 })), 600);
            expectEquals (chart->legendValue (0), juce::String ("40.0%"));
            expectEquals (chart->legendValue (3), juce::String ("10.0%"));
            expect (chart->toggleSeries (0));
            expect (chart->slicePath (0).isEmpty(), "a hidden slice has no wedge");
            expectEquals (chart->legendValue (1), juce::String ("50.0%"), "3 of the 6 that are shown");
            expectEquals (chart->legendValue (2), juce::String ("33.3%"));

            const auto g = chart->geometry();   // 3, 2, 1 now fill the circle: the 3 is 0-180 degrees
            chart->hoverAt (rcAt (g.centre, 0.6 * g.outer, 90.0));
            expectEquals (chart->hoverTarget().index, 1, "the 3 now spans the right half");
        }

        beginTest ("pie: all-zero and missing values: no crash, 0.0% in the legend, No data for a Slice without a number, wedges only where there is a value");
        {
            const auto zero = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B" }), rcNumbers ({ 0, 0 })), 600);
            expectEquals (zero->legendValue (0), juce::String ("0.0%"), "formatStackedValue guards a total of 0");
            expectEquals (zero->visibleTotal(), 0.0);
            ccPaint (*zero);
            zero->hoverAt (zero->geometry().centre);
            expect (! zero->hoverTarget().valid(), "no wedge has any angle");

            const auto missing = rcBuild<PieChart> (rcProps (juce::Array<juce::var> { rcSlice ("A", 3), rcSlice ("B", juce::var()), rcSlice ("C", 1) }, juce::Array<juce::var>()), 600);
            expectEquals ((int) missing->slices().size(), 3);
            expectEquals (missing->slices()[2].label, juce::String ("B"), "no data sorts as 0, after the 1");
            expect (! missing->slices()[2].raw.has_value());
            expectEquals (missing->legendValue (2), juce::String ("No data"));
            expectEquals (missing->legendValue (0), juce::String ("75.0%"), "3 of 4: the missing value is not in the total");
            ccPaint (*missing);

            const auto empty = rcBuild<PieChart> (rcProps (juce::Array<juce::var>(), juce::Array<juce::var>()), 600);
            expect (empty->showsEmptyState());
            ccPaint (*empty);
        }

        beginTest ("pie: a legend click hides a slice by label and a streamed value keeps the hide");
        {
            const auto chart = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 3, 2, 1 })), 600);
            chart->handleClick (chart->legendEntryBounds (1).getCentre().toFloat());
            expect (chart->isHidden (1) && ! chart->isHidden (0));
            chart->update ({ rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 3, 5, 1 })), {} }, RenderContext {});
            expectEquals (chart->slices()[0].label, juce::String ("B"), "B is now the largest");
            expect (chart->isHidden (0), "and B, hidden by its name, is still hidden at its new position");
        }
    }

    //==================================================================================================================
    void pieTheme()
    {
        beginTest ("pie theme: one instance follows light, dark and high contrast; high contrast marks a wedge by more than its colour");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light), dark (theme::Theme::dark), contrast (theme::Theme::highContrast);
            const auto chart = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B", "C", "D" }), rcNumbers ({ 4, 3, 2, 1 })), 600);
            const auto c = chart->geometry().centre;
            const auto p = rcAt (c, 0.7 * chart->geometry().outer, 198.0);
            juce::Array<juce::Colour> seen;

            for (auto* look : { (juce::LookAndFeel*) &light, (juce::LookAndFeel*) &dark })
            {
                chart->setLookAndFeel (look);
                seen.add (ccPaint (*chart).getPixelAt ((int) p.x, (int) p.y));
                expect (rcDistance (seen.getLast(), chart->seriesColour (1)) <= 12.0, "the wedge is the chart colour of the theme now in force");
            }

            expect (rcDistance (seen[0], seen[1]) > 12.0, "light and dark differ");
            chart->setLookAndFeel (&light);
            expect (rcDistance (ccPaint (*chart).getPixelAt ((int) p.x, (int) p.y), seen[0]) <= 4.0, "switching back restores the first colour");

            chart->setLookAndFeel (&contrast);
            int marked = -1;

            for (int i = 0; i < 4; ++i)
                if (! chart->markIsPlain (i))
                    marked = i;

            expect (marked >= 0, "high contrast gives some slice a mark beyond its colour");

            if (marked >= 0)
            {
                const auto img = ccPaint (*chart);
                const auto wedge = chart->slicePath (marked);
                const auto bounds = wedge.getBounds();
                int patterned = 0;

                for (int y = (int) bounds.getY(); y < (int) bounds.getBottom(); ++y)
                    for (int x = (int) bounds.getX(); x < (int) bounds.getRight(); ++x)
                        if (wedge.contains ((float) x - 3.0f, (float) y) && wedge.contains ((float) x + 3.0f, (float) y)
                            && wedge.contains ((float) x, (float) y - 3.0f) && wedge.contains ((float) x, (float) y + 3.0f)
                            && rcDistance (img.getPixelAt (x, y), chart->seriesColour (marked)) > 40.0)
                            ++patterned;

                expect (patterned > 5, "the wedge carries a pattern over its colour, away from its edge");
            }

            chart->setLookAndFeel (nullptr);
        }
    }

    //==================================================================================================================
    void radialChart()
    {
        beginTest ("radial: radii are 0.45 and 0.25 of that of the chart size, bars are (max - min) / n thick with a 2 px gap (RadialChart.tsx:86-87, RadialBars.tsx:46-52)");
        {
            const auto chart = rcBuild<RadialChart> (rcProps (rcStrings ({ "A", "B", "C", "D" }), rcNumbers ({ 4, 3, 2, 1 })), 600);
            const auto g = chart->geometry();
            expectWithinAbsoluteError (g.size, 290.0f, 0.01f);
            expectWithinAbsoluteError (g.maxRadius, 0.45f * 290.0f, 0.01f);
            expectWithinAbsoluteError (g.minRadius, 0.25f * 0.45f * 290.0f, 0.01f);
            expectWithinAbsoluteError (g.thickness, (130.5f - 32.625f) / 4.0f, 0.01f);

            // bar 1 (3 of 4: a 270 degree sweep) lies from min + 1 * t + 2 to min + 2 * t; its middle radius is 70.33
            const double mid = (32.625 + 24.46875 + 2.0 + 32.625 + 2.0 * 24.46875) / 2.0;
            expect (chart->barPath (1).contains (rcAt (g.centre, mid, 135.0).x, rcAt (g.centre, mid, 135.0).y), "inside the sweep");
            expect (! chart->barPath (1).contains (rcAt (g.centre, mid, 315.0).x, rcAt (g.centre, mid, 315.0).y), "the unswept quarter is empty");
            expect (! chart->barPath (1).contains (rcAt (g.centre, 32.625 + 24.46875 + 0.5, 135.0).x, rcAt (g.centre, 32.625 + 24.46875 + 0.5, 135.0).y), "and the 2 px gap under the bar");

            chart->hoverAt (rcAt (g.centre, mid, 135.0));
            expectEquals (chart->hoverTarget().index, 1);
            expectEquals (chart->opacityOf (0), 0.4f);
            expectEquals (chart->opacityOf (1), 1.0f);
            expect (chart->tooltipText() == std::vector<juce::String> { "B", "B 3" });
            chart->hoverAt (rcAt (g.centre, mid, 315.0));
            expect (! chart->hoverTarget().valid(), "hover is on the bar's own shape");
        }

        beginTest ("radial: the sweep is over the largest visible value, so hiding the largest re-spreads the others; all-zero and missing are safe");
        {
            const auto chart = rcBuild<RadialChart> (rcProps (rcStrings ({ "A", "B", "C", "D" }), rcNumbers ({ 4, 3, 2, 1 })), 600);
            expect (chart->toggleSeries (0));
            const auto g = chart->geometry();
            expectWithinAbsoluteError (g.thickness, (130.5f - 32.625f) / 3.0f, 0.01f, "three bars share the room");
            // B (3) is now the longest: a full turn, in the first ring, from 32.625 + 2 to 32.625 + 32.625
            const double mid = (32.625 + 2.0 + 32.625 + 32.625) / 2.0;
            expect (chart->barPath (1).contains (rcAt (g.centre, mid, 300.0).x, rcAt (g.centre, mid, 300.0).y), "a full sweep covers 300 degrees");
            expect (chart->barPath (0).isEmpty(), "the hidden one draws nothing");

            const auto zero = rcBuild<RadialChart> (rcProps (rcStrings ({ "A", "B" }), rcNumbers ({ 0, 0 })), 600);
            ccPaint (*zero);
            zero->hoverAt (rcAt (zero->geometry().centre, 70.0, 10.0));
            expect (! zero->hoverTarget().valid());

            const auto missing = rcBuild<RadialChart> (rcProps (juce::Array<juce::var> { rcSlice ("A", 2), rcSlice ("B", juce::var()) }, juce::Array<juce::var>()), 600);
            expectEquals (missing->legendValue (1), juce::String ("No data"));
            expectEquals (missing->legendValue (0), juce::String ("100.0%"));
            ccPaint (*missing);
        }

        beginTest ("radial theme: one instance follows light and dark and high contrast marks bars apart");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light), dark (theme::Theme::dark), contrast (theme::Theme::highContrast);
            const auto chart = rcBuild<RadialChart> (rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 3, 3, 3 })), 600);
            const auto g = chart->geometry();
            const double mid = g.minRadius + g.thickness * 0.5 + 1.0;   // inside bar 0, full sweep
            const auto p = rcAt (g.centre, mid, 90.0);
            juce::Array<juce::Colour> seen;

            for (auto* look : { (juce::LookAndFeel*) &light, (juce::LookAndFeel*) &dark })
            {
                chart->setLookAndFeel (look);
                seen.add (ccPaint (*chart).getPixelAt ((int) p.x, (int) p.y));
                expect (rcDistance (seen.getLast(), chart->seriesColour (0)) <= 12.0);
            }

            expect (rcDistance (seen[0], seen[1]) > 12.0);
            chart->setLookAndFeel (&contrast);
            expect (! chart->markIsPlain (0) || ! chart->markIsPlain (1) || ! chart->markIsPlain (2), "a bar is told apart by more than colour");
            chart->setLookAndFeel (nullptr);
        }

        beginTest ("radialPanel: the chart keeps one instance as its labels and values land (forward references) and are edited");
        {
            auto registry = formtest::fmRegistry();
            formtest::FmTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (600, 600);
            panel.push ("root = RadialChart(names, nums)\nnames = [\"Apples\", \"Pears\"]\nnums = [4, 6]\n");
            panel.flushForTesting();
            auto* chart = dynamic_cast<RadialChart*> (panel.reconciler().find ("root"));
            expect (chart != nullptr, "root is a RadialChart");

            if (chart == nullptr)
                return;

            panel.end();
            panel.flushForTesting();
            expect (dynamic_cast<RadialChart*> (panel.reconciler().find ("root")) == chart, "the same chart when the program ends");
            expectEquals ((int) chart->slices().size(), 2);
            expectEquals (chart->slices()[0].label, juce::String ("Pears"));

            chart->toggleSeries (0);   // hides Pears
            panel.beginPatch();
            panel.pushPatch ("nums = [9, 6]\n");
            panel.endPatch();
            panel.flushForTesting();
            expect (dynamic_cast<RadialChart*> (panel.reconciler().find ("root")) == chart, "an edit keeps the chart");
            expectEquals (chart->slices()[0].label, juce::String ("Apples"), "9 is now above 6");
            expect (chart->isHidden (1) && ! chart->isHidden (0), "Pears, hidden by name, stays hidden");
            expectEquals ((int) panel.diagnostics().size(), 0);
        }
    }

    //==================================================================================================================
    void singleBar()
    {
        beginTest ("singleBar: a 20 px track across the width, each segment its share of the total (SegmentedBar.tsx:79-87, segmentedBarGeometry.ts:25-28)");
        {
            const auto wide = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 1, 1, 2 })), 600);
            const auto track = wide->trackBounds();
            expectWithinAbsoluteError (track.getWidth(), 600.0f, 0.01f);
            expectWithinAbsoluteError (track.getHeight(), 20.0f, 0.01f);
            expectWithinAbsoluteError (wide->segmentBounds (0).getWidth(), 150.0f, 0.01f);
            expectWithinAbsoluteError (wide->segmentBounds (1).getX(), 150.0f, 0.01f);
            expectWithinAbsoluteError (wide->segmentBounds (2).getX(), 300.0f, 0.01f);
            expectWithinAbsoluteError (wide->segmentBounds (2).getWidth(), 300.0f, 0.01f);

            const auto narrow = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 1, 1, 2 })), 320);
            expectWithinAbsoluteError (narrow->segmentBounds (0).getWidth(), 80.0f, 0.01f);
            expectWithinAbsoluteError (narrow->segmentBounds (2).getWidth(), 160.0f, 0.01f);
            expectEquals (narrow->legendValue (2), juce::String ("50.0%"));
        }

        beginTest ("singleBar: a negative value is 0, a segment is at least 2 px wide, a value that is not a number draws no segment and says No data");
        {
            const auto chart = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 1, -3, 1 })), 600);
            expectWithinAbsoluteError (chart->segmentBounds (0).getWidth(), 300.0f, 0.01f, "the -3 counts as 0 in the total of 2");
            expectWithinAbsoluteError (chart->segmentBounds (1).getWidth(), 2.0f, 0.01f, "min width 2");

            const auto zero = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B" }), rcNumbers ({ 0, 0 })), 600);
            expectWithinAbsoluteError (zero->segmentBounds (0).getWidth(), 2.0f, 0.01f);
            ccPaint (*zero);

            const auto missing = rcBuild<SingleStackedBarChart> (rcProps (juce::Array<juce::var> { rcSlice ("A", 1), rcSlice ("B", juce::var()), rcSlice ("C", 3) }, juce::Array<juce::var>()), 600);
            expect (missing->segmentBounds (1).isEmpty(), "no segment");
            expectEquals (missing->legendValue (1), juce::String ("No data"));
            expectWithinAbsoluteError (missing->segmentBounds (2).getWidth(), 450.0f, 0.01f, "3 of the 4 that have data");
            expect (missing->slices()[1].label == "B", "written order, not sorted");
            ccPaint (*missing);
        }

        beginTest ("singleBar: hover shows Value and Percentage and dims the others to 0.5; the legend does not hide; colours go in order");
        {
            const auto chart = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 1, 1, 2 })), 600);
            const auto r = chart->segmentBounds (2);
            chart->hoverAt (r.getCentre());
            expectEquals (chart->hoverTarget().index, 2);
            expectEquals (chart->opacityOf (0), 0.5f);
            expectEquals (chart->opacityOf (2), 1.0f);
            expect (chart->tooltipText() == std::vector<juce::String> { "C", "Value 2", "Percentage 50.0%" });

            chart->handleClick (chart->legendEntryBounds (0).getCentre().toFloat());
            expect (! chart->isHidden (0), "the single bar only highlights: a legend click hides nothing (SegmentedBar.tsx:28-29)");

            const auto& k = theme::themeOf (*chart);
            expect (chart->seriesColour (0) == k.chart[0] && chart->seriesColour (2) == k.chart[2], "one hue per input index, in order (SegmentedBar.tsx:65-68)");

            const auto pie = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 1, 1, 2 })), 600);
            expect (pie->seriesColour (0) != k.chart[0], "while a pie takes the distributed palette");
        }

        beginTest ("singleBar theme: one instance follows light and dark; high contrast marks segments by more than colour");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light), dark (theme::Theme::dark), contrast (theme::Theme::highContrast);
            const auto chart = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B" }), rcNumbers ({ 1, 1 })), 600);
            const auto p = chart->segmentBounds (0).getCentre();
            juce::Array<juce::Colour> seen;

            for (auto* look : { (juce::LookAndFeel*) &light, (juce::LookAndFeel*) &dark })
            {
                chart->setLookAndFeel (look);
                seen.add (ccPaint (*chart).getPixelAt ((int) p.x, (int) p.y));
                expect (rcDistance (seen.getLast(), chart->seriesColour (0)) <= 12.0);
            }

            expect (rcDistance (seen[0], seen[1]) > 12.0);
            chart->setLookAndFeel (&contrast);
            expect (! chart->markIsPlain (0) || ! chart->markIsPlain (1), "a segment is told apart by more than colour");
            chart->setLookAndFeel (nullptr);
        }

        beginTest ("singleBarPanel: the chart keeps one instance as its labels and values land (forward references) and are edited");
        {
            auto registry = formtest::fmRegistry();
            formtest::FmTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (600, 600);
            panel.push ("root = SingleStackedBarChart(names, nums)\nnames = [\"Web\", \"App\"]\nnums = [1, 3]\n");
            panel.flushForTesting();
            auto* chart = dynamic_cast<SingleStackedBarChart*> (panel.reconciler().find ("root"));
            expect (chart != nullptr, "root is a SingleStackedBarChart");

            if (chart == nullptr)
                return;

            panel.end();
            panel.flushForTesting();
            expect (dynamic_cast<SingleStackedBarChart*> (panel.reconciler().find ("root")) == chart);
            expectEquals ((int) chart->slices().size(), 2);
            expectEquals (chart->slices()[0].label, juce::String ("Web"), "written order");
            expectWithinAbsoluteError (chart->segmentBounds (1).getWidth(), 0.75f * 600.0f, 0.01f);

            panel.beginPatch();
            panel.pushPatch ("nums = [3, 3]\n");
            panel.endPatch();
            panel.flushForTesting();
            expect (dynamic_cast<SingleStackedBarChart*> (panel.reconciler().find ("root")) == chart);
            expectWithinAbsoluteError (chart->segmentBounds (1).getWidth(), 300.0f, 0.01f, "the edit is read in place");
            expectEquals ((int) panel.diagnostics().size(), 0);
        }
    }

    //==================================================================================================================
    static juce::var radarProps (juce::var labels, juce::var series, int height = 0)
    {
        auto props = ccProps (labels, series);

        if (height > 0)
            props.getDynamicObject()->setProperty ("height", height);

        return props;
    }

    void radarGeometry()
    {
        beginTest ("radar: size max (150, min (500, width, height)), radius 0.35 of it, five rings, axis 0 up then clockwise (useRadarChartOrchestrator.ts:85-91, polarUtils.ts:36-38)");
        {
            const auto labels = rcStrings ({ "N", "E", "S", "W" });
            const auto series = ccList ({ ccSeries ("A", rcNumbers ({ 10, 20, 30, 40 })), ccSeries ("B", rcNumbers ({ 5, 5, 5, 5 })) });
            const auto chart = rcBuild<RadarChart> (radarProps (labels, series), 600);
            expectWithinAbsoluteError (chart->chartSize(), 296.0f, 0.01f, "the chart's height is the smaller side");
            expectWithinAbsoluteError (chart->maxRadius(), 0.35f * 296.0f, 0.01f);
            expectWithinAbsoluteError (chart->centre().x, 300.0f, 0.01f);
            expectWithinAbsoluteError (chart->centre().y, 148.0f, 0.01f);
            expect (chart->maxValue() == 40.0);

            const auto rings = chart->ringRadii();
            expectEquals ((int) rings.size(), 5);

            for (int i = 0; i < 5; ++i)
                expectWithinAbsoluteError (rings[(size_t) i], (float) (i + 1) / 5.0f * 0.35f * 296.0f, 0.01f, "ring " + juce::String (i));

            expectWithinAbsoluteError ((float) RadarChart::axisAngle (0, 4), (float) (-rcPi / 2.0), 1e-6f);
            expectWithinAbsoluteError ((float) RadarChart::axisAngle (1, 4), 0.0f, 1e-6f);
            expectWithinAbsoluteError ((float) RadarChart::axisAngle (2, 4), (float) (rcPi / 2.0), 1e-6f);

            // series A, axis 1 (pointing right) at 20 / 40 of the radius; axis 0 (up) at 10 / 40
            const auto v1 = chart->vertex (0, 1), v0 = chart->vertex (0, 0);
            expect (v1.has_value() && v0.has_value());

            if (v1 && v0)
            {
                expectWithinAbsoluteError (v1->x, 300.0f + 0.5f * 103.6f, 0.01f);
                expectWithinAbsoluteError (v1->y, 148.0f, 0.01f);
                expectWithinAbsoluteError (v0->x, 300.0f, 0.01f);
                expectWithinAbsoluteError (v0->y, 148.0f - 0.25f * 103.6f, 0.01f);
            }

            expect (chart->toggleSeries (0));
            expect (! chart->vertex (0, 1).has_value(), "a hidden series has no vertices");
            expect (chart->maxValue() == 5.0, "and the scale follows the visible series (R-C13)");

            const auto big = rcBuild<RadarChart> (radarProps (labels, series, 600), 700);
            expectWithinAbsoluteError (big->chartSize(), 500.0f, 0.01f, "capped at 500");
            const auto tall = rcBuild<RadarChart> (radarProps (labels, series, 600), 320);
            expectWithinAbsoluteError (tall->chartSize(), 320.0f, 0.01f, "the width is the smaller side");
            const auto tiny = rcBuild<RadarChart> (radarProps (labels, series), 100);
            expectWithinAbsoluteError (tiny->chartSize(), 150.0f, 0.01f, "never under 150");
        }

        beginTest ("radar: all-zero values sit on the centre; a missing value breaks the run, starting just after the gap (polarUtils.ts:48-66)");
        {
            const auto labels = rcStrings ({ "N", "E", "S", "W" });
            const auto zero = rcBuild<RadarChart> (radarProps (labels, ccList ({ ccSeries ("A", rcNumbers ({ 0, 0, 0, 0 })) })), 600);
            expect (zero->maxValue() == 0.0);
            const auto v = zero->vertex (0, 2);
            expect (v.has_value() && std::abs (v->x - zero->centre().x) < 0.01f && std::abs (v->y - zero->centre().y) < 0.01f, "the scale runs over 1, so 0 is the centre");
            ccPaint (*zero);

            const auto gap = [&] (juce::var values) { return rcBuild<RadarChart> (radarProps (labels, ccList ({ ccSeries ("A", values) })), 600); };
            expect (gap (rcNumbers ({ 1, 2, 3, 4 }))->runsOf (0) == std::vector<std::vector<int>> { { 0, 1, 2, 3 } }, "no gap: one closed run");
            juce::Array<juce::var> oneMissing { 5, juce::var(), 7, 8 };
            expect (gap (oneMissing)->runsOf (0) == std::vector<std::vector<int>> { { 2, 3, 0 } }, "the run starts after the gap and wraps over axis 0");
            juce::Array<juce::var> two { 5, juce::var(), 7, juce::var() };
            expect (gap (two)->runsOf (0) == std::vector<std::vector<int>> { { 2 }, { 0 } }, "two lone vertices");
            expect (! gap (oneMissing)->vertex (0, 1).has_value(), "the missing axis has no vertex");
            ccPaint (*gap (two));
        }

        beginTest ("radar: hover is the axis nearest the pointer's angle and the tooltip lists each visible series (RadarChart.tsx:60-66)");
        {
            const auto labels = rcStrings ({ "N", "E", "S", "W" });
            const auto chart = rcBuild<RadarChart> (radarProps (labels, ccList ({ ccSeries ("A", rcNumbers ({ 10, 20, 30, 40 })), ccSeries ("B", rcNumbers ({ 1, 2, 3, 4 })) })), 600);
            const auto c = chart->centre();
            chart->hoverAt ({ c.x + 1.0f, c.y + 60.0f });   // straight down: axis 2
            expectEquals (chart->hoverTarget().index, 2);
            expect (chart->tooltipText() == std::vector<juce::String> { "S", "A 30", "B 3" });
            chart->hoverAt ({ c.x - 60.0f, c.y - 2.0f });   // left: axis 3
            expectEquals (chart->hoverTarget().index, 3);
            chart->hoverAt ({ c.x + 40.0f, c.y - 20.0f });  // up and right of the east axis: still axis 1 (angle 26 degrees from east, nearest is east)
            expectEquals (chart->hoverTarget().index, 1);
            expect (chart->toggleSeries (1));
            chart->hoverAt ({ c.x, c.y - 50.0f });
            expect (chart->tooltipText() == std::vector<juce::String> { "N", "A 10" }, "a hidden series is not listed");
        }
    }

    //==================================================================================================================
    void radarLabels()
    {
        beginTest ("radar labels: padding min (16, max (6, 0.15 size - 15)); the room beside a label is measured from its anchor; under 12 px it is hidden (radarLabelLayout.ts:55-57, 85-96)");
        {
            const auto labels = rcStrings ({ "North", "East", "South", "West" });
            const auto series = ccList ({ ccSeries ("A", rcNumbers ({ 1, 2, 3, 4 })) });
            const auto wide = rcBuild<RadarChart> (radarProps (labels, series), 600);
            expectWithinAbsoluteError (wide->labelPadding(), 16.0f, 0.001f, "0.15 * 296 - 15 = 29.4, capped at 16");
            // axis 1 points right: r = 103.6 + 16, anchorX = (600 - 296) / 2 + 148 + 119.6, the room is what is left of 600, less 4
            expectWithinAbsoluteError (wide->labelBudget (1), 600.0f - (152.0f + 148.0f + 119.6f) - 4.0f, 0.01f);
            expectEquals (wide->labelLines (1).size(), 1);
            expectEquals (wide->labelLines (1)[0], juce::String ("East"));

            // 100 px wide: size 150, radius 52.5, padding 22.5 - 15 = 7.5; the anchor is 75 + 60 = 135 of 150, so 150 - 135 - 4 = 11 < 12
            const auto tiny = rcBuild<RadarChart> (radarProps (labels, series), 100);
            expectWithinAbsoluteError (tiny->labelPadding(), 7.5f, 0.001f);
            expectWithinAbsoluteError (tiny->labelBudget (1), 11.0f, 0.01f);
            expect (tiny->labelLines (1).isEmpty(), "11 px is under the 12 px budget: hidden");
            expect (tiny->labelLines (3).isEmpty(), "the same on the left");
            expectWithinAbsoluteError (tiny->labelBudget (0), 2.0f * (75.0f - 4.0f), 0.01f, "above: centred, twice the room to the nearer edge");
            expectEquals (tiny->labelLines (0).size(), 1);
        }

        beginTest ("radar labels: near the sides a label wraps to two lines and the last is cut with an ellipsis, on the top and bottom it is one (radarLabelLayout.ts:83)");
        {
            juce::Array<juce::var> twelve;

            for (int i = 0; i < 12; ++i)
                twelve.add (i == 2 ? "Alpha beta gamma delta epsilon zeta eta theta iota kappa" : "L" + juce::String (i));

            juce::Array<juce::var> values;

            for (int i = 0; i < 12; ++i)
                values.add (i + 1);

            const auto chart = rcBuild<RadarChart> (radarProps (twelve, ccList ({ ccSeries ("A", values) })), 320);
            const auto lines = chart->labelLines (2);   // axis 2 of 12 is at -30 degrees: |sin| 0.5 allows two lines
            const auto room = chart->labelBudget (2);
            expect (room >= 12.0f);
            expectEquals (lines.size(), 2);

            for (auto& line : lines)
                expect (rcTextWidth (line) <= room + 0.5f, "\"" + line + "\" fits the room");

            expect (lines[1].endsWithChar (juce::juce_wchar (0x2026)), "the text does not fit in two lines: the second ends with an ellipsis");
            expectEquals (chart->labelLines (0).size(), 1, "axis 0 is straight up: one line");
        }
    }

    //==================================================================================================================
    void radarSeries()
    {
        beginTest ("radarPanel: the chart keeps one instance as Series land and are edited, and the hide stays");
        {
            auto registry = formtest::fmRegistry();
            formtest::FmTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (600, 600);
            panel.push ("root = RadarChart([\"A\", \"B\", \"C\"], [s1, s2])\n");
            panel.flushForTesting();
            auto* chart = dynamic_cast<RadarChart*> (panel.reconciler().find ("root"));
            expect (chart != nullptr, "root is a RadarChart");

            if (chart == nullptr)
                return;

            panel.push ("s1 = Series(\"S1\", [1, 2, 3])\ns2 = Series(\"S2\", [3, 4, 5])\n");
            panel.end();
            panel.flushForTesting();
            expect (dynamic_cast<RadarChart*> (panel.reconciler().find ("root")) == chart, "the same chart as the series land");
            expectEquals (chart->chartData().seriesCount(), 2);
            expectEquals (chart->getNumChildComponents(), 2, "the two Series parts are mounted");

            for (auto* c : chart->getChildren())
                expect (! c->isVisible(), "a Series part draws nothing");

            chart->toggleSeries (1);
            expect (chart->maxValue() == 3.0, "the scale is over the one that is shown");

            panel.beginPatch();
            panel.pushPatch ("s1 = Series(\"S1\", [5, 6, 7])\n");
            panel.endPatch();
            panel.flushForTesting();
            expect (dynamic_cast<RadarChart*> (panel.reconciler().find ("root")) == chart, "an edit keeps the chart");
            expect (chart->maxValue() == 7.0, "the edited values are read");
            expect (chart->isHidden (1), "the hide stays");
            expectEquals ((int) panel.diagnostics().size(), 0);
        }

        beginTest ("pieStreaming: a Pie keeps one instance as its labels and values land, are edited, and a hide by label stays");
        {
            auto registry = formtest::fmRegistry();
            formtest::FmTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (600, 600);
            panel.push ("root = PieChart(names, nums, \"donut\")\nnames = [\"Apples\", \"Pears\"]\nnums = [4, 6]\n");
            panel.flushForTesting();
            auto* chart = dynamic_cast<PieChart*> (panel.reconciler().find ("root"));
            expect (chart != nullptr, "root is a PieChart");

            if (chart == nullptr)
                return;

            expect (chart->isDonut(), "the variant is read");
            panel.end();
            panel.flushForTesting();
            expect (dynamic_cast<PieChart*> (panel.reconciler().find ("root")) == chart);
            expectEquals (chart->slices()[0].label, juce::String ("Pears"));
            chart->toggleSeries (0);

            panel.beginPatch();
            panel.pushPatch ("nums = [9, 6]\n");
            panel.endPatch();
            panel.flushForTesting();
            expect (dynamic_cast<PieChart*> (panel.reconciler().find ("root")) == chart, "an edit keeps the chart");
            expectEquals (chart->slices()[0].label, juce::String ("Apples"));
            expect (chart->isHidden (1) && ! chart->isHidden (0), "Pears stays hidden by its name");
            expectEquals ((int) panel.diagnostics().size(), 0);
        }

        beginTest ("radarMarks: high contrast marks series 0's vertices, the plain theme draws only the outline");
        {
            theme::OpenUILookAndFeel contrast (theme::Theme::highContrast), light (theme::Theme::light);
            const auto chart = rcBuild<RadarChart> (radarProps (rcStrings ({ "N", "E", "S", "W" }), ccList ({ ccSeries ("A", rcNumbers ({ 40, 20, 20, 20 })), ccSeries ("B", rcNumbers ({ 10, 10, 10, 10 })) })), 600);
            const auto probes = [&]
            {
                const auto v = *chart->vertex (0, 0);   // the top axis: both outline edges leave it downwards
                const auto x = (int) std::lround (v.x), y = (int) std::lround (v.y);
                return std::vector<juce::Point<int>> { { x, y - 2 }, { x - 2, y - 2 }, { x + 2, y - 2 } };
            };
            const auto strength = [&] { return rcStrength (ccPaint (*chart), probes(), theme::themeOf (*chart).panel); };

            chart->setLookAndFeel (&light);
            expect (strength() < 8.0, "the plain theme: bare ground above the vertex");
            chart->setLookAndFeel (&contrast);
            expect (! chart->markIsPlain (0), "high contrast gives series 0 a mark");
            expect (strength() > 20.0, "and it shows around the vertex, off the outline");
            chart->setLookAndFeel (nullptr);
        }
    }

    //==================================================================================================================
    void radarTheme()
    {
        beginTest ("radar theme: one instance follows light and dark, the outline wears the chart colour of the theme in force");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light), dark (theme::Theme::dark);
            const auto chart = rcBuild<RadarChart> (radarProps (rcStrings ({ "N", "E", "S", "W" }), ccList ({ ccSeries ("A", rcNumbers ({ 40, 40, 40, 40 })) })), 600);
            const auto a = *chart->vertex (0, 1), b = *chart->vertex (0, 2);
            const auto mid = (a + b) / 2.0f;
            juce::Array<juce::Colour> seen;

            for (auto* look : { (juce::LookAndFeel*) &light, (juce::LookAndFeel*) &dark })
            {
                chart->setLookAndFeel (look);
                const auto img = ccPaint (*chart);
                double best = 1.0e9;
                juce::Colour found;

                for (int dy = -2; dy <= 2; ++dy)
                    for (int dx = -2; dx <= 2; ++dx)
                    {
                        const auto px = img.getPixelAt ((int) mid.x + dx, (int) mid.y + dy);

                        if (rcDistance (px, chart->seriesColour (0)) < best)
                        {
                            best = rcDistance (px, chart->seriesColour (0));
                            found = px;
                        }
                    }

                expect (best <= 30.0, "the outline is the chart colour of the theme now in force");
                seen.add (found);
            }

            expect (rcDistance (seen[0], seen[1]) > 12.0, "light and dark differ");
            chart->setLookAndFeel (nullptr);
        }
    }

    //==================================================================================================================
    void registered()
    {
        beginTest ("roundRegistered: the four charts and Slice are standard components; the data parts are Slice and Series");
        {
            render::ComponentRegistry registry;
            render::registerStandardComponents (registry);
            const auto spec = registry.librarySpec();

            for (const juce::String name : { "RadarChart", "PieChart", "RadialChart", "SingleStackedBarChart", "Slice" })
                expect (registry.find (name, spec) != nullptr, name + " is registered against the vendored schema");

            const auto* radar = registry.find ("RadarChart", spec);
            const auto* pie = registry.find ("PieChart", spec);
            const auto* slice = registry.find ("Slice", spec);

            if (radar == nullptr || pie == nullptr || slice == nullptr)
                return;

            expect (radar->slots.contains ("series"));
            expect (pie->slots.isEmpty() && slice->slots.isEmpty(), "the slice charts take plain arrays; Slice is a data-only part");
            expect (dynamic_cast<RadarChart*> (radar->create().get()) != nullptr && dynamic_cast<PieChart*> (pie->create().get()) != nullptr);
        }
    }
};

static RoundChartTests roundChartTests;
