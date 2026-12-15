#include "RoundChartSupport.h"

// Pie tests (task 1.5, MOO-949), split from the original RoundChartTests.cpp to stay under 800 lines.
class RoundPieTests final : public juce::UnitTest
{
public:
    RoundPieTests() : juce::UnitTest ("Round charts", "render") {}

    void runTest() override
    {
        pieGeometry();
        pieHits();
        pieHover();
        pieData();
        pieTheme();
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
    void pieHover()
    {
        // PieSlices.tsx:198-212: the track and the band sit in one translated <g>, so the whole wedge moves out on hover.
        beginTest ("pie: on hover a donut's track moves out with its band (PieSlices.tsx:198-212)");
        {
            const auto chart = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B", "C", "D" }), rcNumbers ({ 4, 3, 2, 1 }), "donut"), 600);
            const auto& k = theme::themeOf (*chart);
            const auto g = chart->geometry();
            expect (rcDistance (k.ground, k.panel) > 12.0, "the test needs a track colour that differs from the panel");
            // 3 px past the hole along slice A's bisector: the track at rest, the hole once the track has lifted 8 px outward
            const auto probe = rcAt (g.centre, g.hole + 3.0, 72.0);
            expect (rcDistance (ccPaint (*chart).getPixelAt ((int) probe.x, (int) probe.y), k.ground) <= 8.0, "at rest it is the track (--openui-sunk, nearer ground than hairline)");
            chart->hoverAt (rcAt (g.centre, 0.95 * g.outer, 72.0));
            expectEquals (chart->hoverTarget().index, 0);
            expect (rcDistance (ccPaint (*chart).getPixelAt ((int) probe.x, (int) probe.y), k.panel) <= 8.0, "hovered, the track has moved on and the hole shows");
        }

        // polarUtils.ts:18-29 getSliceStyle: the hovered slice gets filter brightness(1.08), every channel times 1.08.
        beginTest ("pie and radial: the hovered slice is its colour times 1.08 and the others are not brightened (polarUtils.ts:18-29)");
        {
            const auto chart = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B", "C", "D" }), rcNumbers ({ 4, 3, 2, 1 })), 600);
            const auto c = chart->geometry().centre;
            const auto p = rcAt (c, 0.6 * chart->geometry().outer, 72.0);
            const auto base = chart->seriesColour (0);
            const auto scale = [] (juce::uint8 v) { return (juce::uint8) std::min (255, (int) std::lround (v * 1.08)); };
            const auto want = juce::Colour (scale (base.getRed()), scale (base.getGreen()), scale (base.getBlue()));
            expect (rcDistance (want, base) > 12.0, "the colour is far enough from white for 1.08 to show");
            expect (rcDistance (ccPaint (*chart).getPixelAt ((int) p.x, (int) p.y), base) <= 6.0, "at rest it is the series colour");
            chart->hoverAt (p);
            expect (rcDistance (ccPaint (*chart).getPixelAt ((int) p.x, (int) p.y), want) <= 6.0, "hovered it is brighter by 8 percent");
        }

        // fillSeries at brightness 1 (every chart but a hovered pie or radial slice) must not touch the colour: the HSB round trip can move a channel
        // by one level, so Bar, Line, Area and HorizontalBar fills would no longer be exactly the palette.
        beginTest ("fillSeries: at brightness 1 a slice is exactly its palette colour, in each theme and for all 11 colours");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light), dark (theme::Theme::dark);

            for (auto* look : { (juce::LookAndFeel*) &light, (juce::LookAndFeel*) &dark })
            {
                const auto chart = rcBuild<PieChart> (rcProps (rcStrings ({ "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k" }),
                                                               rcNumbers ({ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 })), 600);
                chart->setLookAndFeel (look);
                const auto img = ccPaint (*chart);
                const auto g = chart->geometry();
                int exact = 0;

                for (int i = 0; i < 11; ++i)
                {
                    const auto p = rcAt (g.centre, 0.6 * g.outer, (i + 0.5) * 360.0 / 11.0);
                    exact += rcDistance (img.getPixelAt ((int) p.x, (int) p.y), chart->seriesColour (i)) == 0.0 ? 1 : 0;
                }

                expectEquals (exact, 11, "every probe is the palette colour to the byte");
                chart->setLookAndFeel (nullptr);
            }
        }

        // R-C22: CSS brightness(1.08) scales each channel and clamps each; withMultipliedBrightness scales HSB brightness and clamps at 1. Equal while the
        // brightest channel x 1.08 <= 255 (channel <= 236); above that JUCE brightens less. This checks the dark palette in the range where they agree.
        beginTest ("pie hover in the dark palette: colours whose channels stay under 237 are the CSS per-channel scaling");
        {
            theme::OpenUILookAndFeel dark (theme::Theme::dark);
            int checked = 0;

            for (int i = 0; i < 11; ++i)
            {
                auto chart = rcBuild<PieChart> (rcProps (rcStrings ({ "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k" }),
                                                         rcNumbers ({ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 })), 600);
                chart->setLookAndFeel (&dark);
                const auto base = chart->seriesColour (i);

                if (std::max ({ base.getRed(), base.getGreen(), base.getBlue() }) > 236)
                {
                    chart->setLookAndFeel (nullptr);
                    continue;
                }

                const auto scale = [] (juce::uint8 v) { return (juce::uint8) std::min (255, (int) std::lround (v * 1.08)); };
                const auto want = juce::Colour (scale (base.getRed()), scale (base.getGreen()), scale (base.getBlue()));
                const auto p = rcAt (chart->geometry().centre, 0.6 * chart->geometry().outer, (i + 0.5) * 360.0 / 11.0);
                chart->hoverAt (p);
                expectEquals (chart->hoverTarget().index, i);
                expect (rcDistance (ccPaint (*chart).getPixelAt ((int) p.x, (int) p.y), want) <= 6.0, "dark slice " + juce::String (i) + " hovered");
                ++checked;
                chart->setLookAndFeel (nullptr);
            }

            expect (checked >= 3, "the dark palette has colours in the range where the two scalings agree, checked " + juce::String (checked));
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

        // StackedLegendView.tsx:95-97 sums the raw values, so a negative one counts in the total and shows a negative share;
        // formatStackedValue (stackedLegendLayout.ts:28) is value / total. The wedge angle is clamped at 0 (d3 pie).
        beginTest ("pie: the legend total includes a negative value; the wedge angle for it is 0");
        {
            const auto chart = rcBuild<PieChart> (rcProps (rcStrings ({ "A", "B" }), rcNumbers ({ 3, -1 })), 600);
            expectEquals (chart->legendValue (0), juce::String ("150.0%"), "3 of a total of 2");
            expectEquals (chart->legendValue (1), juce::String ("-50.0%"));
            expect (chart->slicePath (1).isEmpty() || chart->slicePath (1).getBounds().isEmpty(), "no arc for a negative value");
        }

        // helpers.ts:64-69 buildSliceData: no filter on the category's type
        beginTest ("pie: a legacy Slice whose category is not a string is still a row");
        {
            auto* c = new lang::ComponentValue ("Slice", "x");
            c->setProperty ("category", 42);
            c->setProperty ("value", 5);
            const auto chart = rcBuild<PieChart> (rcProps (juce::Array<juce::var> { juce::var (c) }, juce::Array<juce::var>()), 600);
            expectEquals ((int) chart->slices().size(), 1);

            if (! chart->slices().empty())
                expectEquals (chart->slices()[0].label, juce::String ("42"));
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

static RoundPieTests roundPieTests;
