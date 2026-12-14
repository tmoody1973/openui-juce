#include "RoundChartSupport.h"
#include <openui_juce/components/charts/Scatter.h>
#include <openui_juce/components/charts/ChartFrameParts.h>

// ScatterChart, ScatterSeries and Point (task 1.6, MOO-949). Every number is worked out from the reference source
// (useScatterChartOrchestrator.ts, ScatterDots.tsx, d3-scale), not read back from the chart. Offscreen only.
class ScatterTests final : public juce::UnitTest
{
public:
    ScatterTests() : juce::UnitTest ("Scatter chart", "render") {}

    void runTest() override
    {
        domainAndGeometry();
        hovering();
        painting();
        registered();
        axesBuiltOnce();
        hoverFollowsDot();
        degenerateData();
        zeroLine();
        nonFinite();
        badElements();
        hoveredPaintOpensNoLayers();
        hoverKeyedByName();
        hoverKeepsIndexForDuplicateNames();
    }

private:
    struct Pt { juce::var x, y; };

    static juce::var scPoint (juce::var x, juce::var y, juce::var z = {})
    {
        auto* c = new lang::ComponentValue ("Point", "p");
        c->setProperty ("x", x);
        c->setProperty ("y", y);

        if (! z.isVoid())
            c->setProperty ("z", z);

        return juce::var (c);
    }

    static juce::var scSet (const juce::String& name, std::initializer_list<Pt> points)
    {
        juce::Array<juce::var> list;

        for (const auto& p : points)
            list.add (scPoint (p.x, p.y));

        auto* c = new lang::ComponentValue ("ScatterSeries", name);
        c->setProperty ("name", name);
        c->setProperty ("points", list);
        return juce::var (c);
    }

    static juce::var scProps (std::initializer_list<juce::var> sets, const juce::String& xLabel = {}, const juce::String& yLabel = {})
    {
        juce::Array<juce::var> list;

        for (const auto& s : sets)
            list.add (s);

        auto* o = new juce::DynamicObject();
        o->setProperty ("datasets", list);

        if (xLabel.isNotEmpty())
            o->setProperty ("xLabel", xLabel);

        if (yLabel.isNotEmpty())
            o->setProperty ("yLabel", yLabel);

        return juce::var (o);
    }

    static std::unique_ptr<ScatterChart> scBuild (const juce::var& props, int width = 600)  { return rcBuild<ScatterChart> (props, width); }

    static float scAxisWidth (std::initializer_list<const char*> ticks)
    {
        std::vector<juce::String> t;

        for (auto* s : ticks)
            t.emplace_back (s);

        return (float) yAxisWidth (t, chartLabelFont());
    }

    //==================================================================================================================
    void domainAndGeometry()
    {
        beginTest ("scatter geometry: plot is 10 px below the top, 28 px above the bottom, left of it the y axis; scales run niced over the data (orchestrator :135-161)");
        {
            const auto chart = scBuild (scProps ({ scSet ("A", { { 0, 0 }, { 10, 100 } }) }));
            const auto yAw = scAxisWidth ({ "0", "10", "20", "30", "40", "50", "60", "70", "80", "90", "100" });
            const auto g = chart->geometry();
            expectWithinAbsoluteError (g.yAxisWidth, yAw, 0.01f, "the widest tick plus 10");
            expectWithinAbsoluteError (g.plot.getX(), yAw, 0.01f);
            expectWithinAbsoluteError (g.plot.getY(), 10.0f, 0.01f, "CHART_MARGIN_TOP");
            expectWithinAbsoluteError (g.plot.getWidth(), 600.0f - yAw, 0.01f);
            expectWithinAbsoluteError (g.plot.getHeight(), 296.0f - 10.0f - 28.0f, 0.01f, "296 less the margin and X_AXIS_HEIGHT");
            expect (g.x.domain[0] == 0.0 && g.x.domain[1] == 10.0 && g.y.domain[0] == 0.0 && g.y.domain[1] == 100.0);

            const auto low = chart->dotCentre (0, 0), high = chart->dotCentre (0, 1);
            expectWithinAbsoluteError (low.x, yAw, 0.01f);
            expectWithinAbsoluteError (low.y, 268.0f, 0.01f, "y is flipped: the smallest value at the bottom of the plot");
            expectWithinAbsoluteError (high.x, 600.0f, 0.01f);
            expectWithinAbsoluteError (high.y, 10.0f, 0.01f);

            const auto xCount = std::max (2, (int) std::floor ((600.0f - yAw) / 60.0f));
            const auto expectedX = LinearScale { { 0.0, 10.0 }, { 0.0, 1.0 } }.ticks (xCount);
            expect (g.xTicks == expectedX, "x ticks: max (2, floor (width / 60)) of them");
            const auto expectedY = LinearScale { { 0.0, 100.0 }, { 0.0, 1.0 } }.ticks (tickCountFor (258.0));
            expect (g.yTicks == expectedY, "y ticks: max (2, floor (height / 40)) of them");
        }

        beginTest ("scatter domain: both axes are niced and neither is forced to include 0 (includeZero false)");
        {
            const auto chart = scBuild (scProps ({ scSet ("A", { { 12, 520 }, { 37, 900 } }) }));
            const auto g = chart->geometry();
            expect (g.x.domain[0] == 12.0 && g.x.domain[1] == 38.0, "[12, 37] niced by step 2 gives [12, 38]: got " + juce::String (g.x.domain[0]) + ", " + juce::String (g.x.domain[1]));
            expect (g.y.domain[0] == 500.0 && g.y.domain[1] == 900.0, "[520, 900] niced by step 50 gives [500, 900]: got " + juce::String (g.y.domain[0]) + ", " + juce::String (g.y.domain[1]));
        }

        beginTest ("scatter domain: spans every dataset, hidden or not (orchestrator :111-132, unlike the cartesian charts' visible-only rule)");
        {
            const auto chart = scBuild (scProps ({ scSet ("A", { { 0, 0 }, { 1, 1 } }), scSet ("B", { { 0, 0 }, { 100, 100 } }) }));
            const auto before = chart->geometry();
            expect (chart->toggleSeries (1), "hide B");
            const auto after = chart->geometry();
            expect (before.x.domain == after.x.domain && before.y.domain == after.y.domain, "hiding a dataset leaves both domains alone");
            expect (after.x.domain[1] == 100.0 && after.y.domain[1] == 100.0, "and they still reach B's 100");
            const auto a1 = chart->dotCentre (0, 1);
            expectWithinAbsoluteError (a1.x, after.plot.getX() + 0.01f * after.plot.getWidth(), 0.01f, "A's point (1, 1) sits 1% along");
        }

        beginTest ("scatter domain: nothing plottable falls back to 0..100 on both axes and shows the empty state");
        {
            const auto none = scBuild (scProps ({}));
            expect (none->showsEmptyState() && none->geometry().x.domain == std::array<double, 2> { 0.0, 100.0 } && none->geometry().y.domain == std::array<double, 2> { 0.0, 100.0 }, "no datasets");
            const auto bare = scBuild (scProps ({ scSet ("A", {}), scSet ("B", { { "a", 1 }, { 2, juce::var() } }) }));
            expect (bare->showsEmptyState(), "datasets with no point whose x and y are both numbers");
            expect (bare->geometry().x.domain == std::array<double, 2> { 0.0, 100.0 });
            expectEquals ((int) bare->datasets().size(), 2, "both datasets are still read, for the legend");
        }

        beginTest ("scatter data: a point is kept only when x and y both coerce to a number; z is unused (scatterChartUtils.ts, ScatterChart.ts)");
        {
            const auto chart = scBuild (scProps ({ scSet ("A", { { 1, 2 }, { 3, juce::var() }, { "7", "8" }, { 9, "x" } }) }));
            const auto& pts = chart->datasets()[0].points;
            expectEquals ((int) pts.size(), 2);

            if (pts.size() == 2)
            {
                expect (pts[0].x == 1.0 && pts[0].y == 2.0 && pts[0].sourceIndex == 0);
                expect (pts[1].x == 7.0 && pts[1].y == 8.0 && pts[1].sourceIndex == 2, "a numeric string is a number");
            }

            juce::Array<juce::var> list;
            list.add (scPoint (0, 0, 1.0e9));
            list.add (scPoint (10, 100, -5));
            auto* s = new lang::ComponentValue ("ScatterSeries", "z");
            s->setProperty ("name", "Z");
            s->setProperty ("points", list);
            const auto withZ = scBuild (scProps ({ juce::var (s) }));
            const auto plain = scBuild (scProps ({ scSet ("Z", { { 0, 0 }, { 10, 100 } }) }));
            expect (withZ->geometry().x.domain == plain->geometry().x.domain && withZ->geometry().y.domain == plain->geometry().y.domain, "z does not widen a domain");
        }
    }

    //==================================================================================================================
    void hovering()
    {
        beginTest ("scatter hover: the nearest visible dot within 30 px wins, farther than that nothing (SNAP_RADIUS, orchestrator :164-197)");
        {
            const auto chart = scBuild (scProps ({ scSet ("A", { { 0, 0 }, { 10, 100 } }), scSet ("B", { { 5, 50 } }) }));
            const auto c = chart->dotCentre (0, 0);
            chart->hoverAt ({ c.x + 29.0f, c.y });
            expect (chart->hoverTarget().valid() && chart->pointOf (chart->hoverTarget()) == std::make_pair (0, 0), "29 px away snaps");
            chart->hoverAt ({ c.x + 31.0f, c.y });
            expect (! chart->hoverTarget().valid(), "31 px away does not");

            const auto b = chart->dotCentre (1, 0), a1 = chart->dotCentre (0, 1);
            chart->hoverAt ({ b.x - 3.0f, b.y + 2.0f });
            expect (chart->pointOf (chart->hoverTarget()) == std::make_pair (1, 0), "the nearest of several");
            chart->hoverAt ({ a1.x - 4.0f, a1.y + 4.0f });
            expect (chart->pointOf (chart->hoverTarget()) == std::make_pair (0, 1));
        }

        beginTest ("scatter hover: only inside the plot rectangle, and a hidden dataset's dots cannot be hovered");
        {
            const auto chart = scBuild (scProps ({ scSet ("A", { { 0, 0 }, { 10, 100 } }), scSet ("B", { { 5, 50 } }) }));
            const auto g = chart->geometry();
            const auto c = chart->dotCentre (0, 0);
            chart->hoverAt ({ g.plot.getX() - 5.0f, c.y });
            expect (! chart->hoverTarget().valid(), "left of the plot, over the y axis, the pointer is outside the plot group");
            chart->hoverAt ({ c.x + 2.0f, g.plot.getBottom() + 5.0f });
            expect (! chart->hoverTarget().valid(), "below it, over the x axis");

            const auto b = chart->dotCentre (1, 0);
            expect (chart->toggleSeries (1));
            chart->hoverAt (b);
            expect (! chart->hoverTarget().valid(), "B is hidden and A is more than 30 px away");
            expect (! chart->toggleSeries (0), "the last visible dataset cannot be hidden");
        }

        beginTest ("scatter hover: the dot grows to 6, the other datasets dim to 0.3, the tooltip is the dataset name then X and Y (ScatterDots.tsx:20-75, :240-250)");
        {
            const auto chart = scBuild (scProps ({ scSet ("Group A", { { 7.3, 63 } }), scSet ("Group B", { { 0, 0 }, { 10, 100 } }) }));
            expectEquals (chart->radiusOf (0, 0), 4.0f);
            expectEquals (chart->opacityOf (0), 1.0f);
            expectEquals (chart->opacityOf (1), 1.0f);
            chart->hoverAt (chart->dotCentre (0, 0));
            expectEquals (chart->radiusOf (0, 0), 6.0f, "4 x 1.5");
            expectEquals (chart->radiusOf (1, 0), 4.0f);
            expectEquals (chart->opacityOf (0), 1.0f);
            expectEquals (chart->opacityOf (1), 0.3f);
            const auto text = chart->tooltipText();
            expectEquals ((int) text.size(), 3);

            if (text.size() == 3)
            {
                expectEquals (text[0], juce::String ("Group A"));
                expectEquals (text[1], juce::String ("X 7.3"), "no xLabel: X");
                expectEquals (text[2], juce::String ("Y 63"), "no yLabel: Y");
            }

            const auto named = scBuild (scProps ({ scSet ("S", { { 1234.5, 2 } }) }, "Height", "Weight"));
            named->hoverAt (named->dotCentre (0, 0));
            const auto t = named->tooltipText();
            expect (t == std::vector<juce::String> { "S", "Height 1,234.5", "Weight 2" }, "the axis labels name the rows and the value is the tooltip format");
        }

        beginTest ("scatter legend: one entry per dataset, a dataset with no points too");
        {
            const auto chart = scBuild (scProps ({ scSet ("A", { { 1, 1 } }), scSet ("Empty", {}) }));
            expect (! chart->legendEntryBounds (0).isEmpty() && ! chart->legendEntryBounds (1).isEmpty());
            expect (chart->toggleSeries (0), "any entry but the last shown can be hidden");
            expect (chart->isHidden (0) && ! chart->isHidden (1));
        }
    }

    //==================================================================================================================
    void painting()
    {
        beginTest ("scatter paint: a dot is the series colour in a disc of 4 less its 1.5 ring; hovered, 6; a dimmed dataset is 0.3 over the ground");
        {
            const auto chart = scBuild (scProps ({ scSet ("A", { { 7.3, 63 } }), scSet ("B", { { 0, 0 }, { 10, 100 }, { 3.4, 27 } }) }));
            const auto& k = theme::themeOf (*chart);
            const auto colourA = chart->seriesColour (0), colourB = chart->seriesColour (1);
            expect (rcDistance (colourA, k.panel) > 40 && rcDistance (colourB, k.panel) > 40, "the test needs both colours apart from the panel");
            const auto a = chart->dotCentre (0, 0), b = chart->dotCentre (1, 2);
            const auto at = [] (const juce::Image& img, juce::Point<float> c, float dx, float dy) { return img.getPixelAt ((int) std::floor (c.x + dx), (int) std::floor (c.y + dy)); };

            auto img = ccPaint (*chart);
            expect (rcDistance (at (img, a, 0.0f, 0.0f), colourA) <= 12, "the dot's centre is its series colour");
            expect (rcDistance (at (img, a, 4.5f, 0.0f), k.panel) <= 12, "at 4.5 px, a plain dot's ring is the panel colour");
            expect (rcDistance (at (img, a, 8.0f, 0.0f), k.panel) <= 12, "and beyond it nothing");
            expect (rcDistance (at (img, b, 0.0f, 0.0f), colourB) <= 12, "dataset B's dot is its own colour");

            chart->hoverAt (a);
            img = ccPaint (*chart);
            expect (rcDistance (at (img, a, 4.5f, 0.0f), colourA) <= 12, "hovered, the disc reaches 5.25 px: 4.5 px is still the series colour");
            const auto dimmed = k.panel.interpolatedWith (colourB, 0.3f);
            expect (rcDistance (at (img, b, 0.0f, 0.0f), dimmed) <= 12, "B dims to 0.3 over the panel while A's dot is hovered");

            chart->clearHover();
            img = ccPaint (*chart);
            expect (rcDistance (at (img, b, 0.0f, 0.0f), colourB) <= 12, "and recovers when the hover ends");
        }

        beginTest ("scatter paint: nothing is shown by colour alone; high contrast marks datasets apart and a theme switch keeps the instance");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light), contrast (theme::Theme::highContrast);
            const auto chart = scBuild (scProps ({ scSet ("A", { { 0, 0 }, { 10, 100 } }), scSet ("B", { { 2.3, 41 } }), scSet ("C", { { 6.4, 71 } }) }));   // A anchors the domain, so B and C sit well inside the plot
            chart->setLookAndFeel (&contrast);
            int marked = -1;

            for (int i = 1; i < 3; ++i)
                if (! chart->markIsPlain (i))
                    marked = i;

            expect (marked >= 1, "high contrast gives a dataset a mark beyond its colour");

            if (marked < 1)
                return;

            const auto centre = chart->dotCentre (marked, 0);
            const auto mark = chart->seriesMark (marked).marker;
            const auto img = ccPaint (*chart);
            const auto& k = theme::themeOf (*chart);
            const auto shape = frameparts::frameMarkerPath (mark, centre, ScatterChart::dotRadius);
            const auto probe = shape.getBounds().getCentre();
            expect (rcDistance (img.getPixelAt ((int) probe.x, (int) probe.y), chart->seriesColour (marked)) <= 24 || mark == theme::MarkerShape::cross || mark == theme::MarkerShape::plus,
                    "the mark's body is drawn in the series colour");
            expect (rcDistance (img.getPixelAt ((int) centre.x, (int) centre.y), k.panel) > 12, "the dot is there");
            chart->setLookAndFeel (&light);
            chart->setLookAndFeel (nullptr);
        }
    }

    //==================================================================================================================
    // Fix rounds 1 and 2 (MOO-949)
    void axesBuiltOnce()
    {
        beginTest ("scatter cost: a paint and a hit test work the axes out once each, not once per dot (review Important 1)");
        {
            std::initializer_list<int> counts { 50, 200 };

            for (const auto n : counts)
            {
                juce::Array<juce::var> pts;

                for (int i = 0; i < n; ++i)
                    pts.add (scPoint (i, (i * 7) % 31));

                auto* series = new lang::ComponentValue ("ScatterSeries", "s");
                series->setProperty ("name", "S");
                series->setProperty ("points", pts);
                const auto chart = scBuild (scProps ({ juce::var (series) }));
                const auto before = chart->geometryRuns();
                ccPaint (*chart);
                const auto paintRuns = chart->geometryRuns() - before;
                const auto mid = chart->geometryRuns();
                chart->hoverAt (chart->dotCentre (0, n / 2));
                const auto hoverRuns = chart->geometryRuns() - mid - 1;   // that dotCentre call is one build
                expect (paintRuns <= 2, juce::String (n) + " points: a paint built the axes " + juce::String (paintRuns) + " times");
                expect (hoverRuns <= 2, juce::String (n) + " points: a hit test built the axes " + juce::String (hoverRuns) + " times");
            }
        }
    }

    void hoverFollowsDot()
    {
        beginTest ("scatter hover: an edit that adds a point to an earlier dataset keeps the hover on the same dot (review Minor 1)");
        {
            auto registry = formtest::fmRegistry();
            formtest::FmTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (600, 600);
            panel.push ("root = ScatterChart([a, b])\na = ScatterSeries(\"A\", [Point(1, 2), Point(3, 4)])\nb = ScatterSeries(\"B\", [Point(5, 6), Point(7, 9)])\n");
            panel.end();
            panel.flushForTesting();
            auto* chart = dynamic_cast<ScatterChart*> (panel.reconciler().find ("root"));
            expect (chart != nullptr);

            if (chart == nullptr)
                return;

            chart->hoverAt (chart->dotCentre (1, 1));
            expect (chart->pointOf (chart->hoverTarget()) == std::make_pair (1, 1), "hovering B's second dot");
            panel.beginPatch();
            panel.pushPatch ("a = ScatterSeries(\"A\", [Point(0, 0), Point(1, 2), Point(3, 4)])\n");
            panel.endPatch();
            panel.flushForTesting();
            expect (chart->pointOf (chart->hoverTarget()) == std::make_pair (1, 1), "still B's second dot after A gained a point");
            expectWithinAbsoluteError (chart->opacityOf (0), ScatterChart::dimmedOpacity, 0.001f, "A is dimmed for it");

            panel.beginPatch();
            panel.pushPatch ("b = ScatterSeries(\"B\", [Point(5, 6)])\n");
            panel.endPatch();
            panel.flushForTesting();
            expect (! chart->hoverTarget().valid(), "the hovered dot is gone, so the hover is gone");
            expectWithinAbsoluteError (chart->opacityOf (0), 1.0f, 0.001f, "and nothing is dimmed");
        }
    }

    void degenerateData()
    {
        beginTest ("scatter data: one point and all-equal points sit at the middle of the plot, with no crash (d3 maps a zero span to 0.5)");
        {
            for (const auto& chart : { scBuild (scProps ({ scSet ("A", { { 5, 7 } }) })), scBuild (scProps ({ scSet ("A", { { 5, 7 }, { 5, 7 }, { 5, 7 } }) })) })
            {
                const auto g = chart->geometry();
                const auto c = chart->dotCentre (0, 0);
                expectWithinAbsoluteError (c.x, g.plot.getCentreX(), 1.0f, "x at the middle");
                expectWithinAbsoluteError (c.y, g.plot.getCentreY(), 1.0f, "y at the middle");
                expect (! g.xTicks.empty() && ! g.yTicks.empty(), "ticks exist");
                expect (ccPaint (*chart).isValid());
            }
        }
    }

    void zeroLine()
    {
        beginTest ("scatter data: a y domain across zero gets a solid zero line; a dashed one has gaps (Grid.tsx zero line)");
        {
            const auto chart = scBuild (scProps ({ scSet ("A", { { 0, -50 }, { 10, 50 } }) }));
            const auto g = chart->geometry();
            expect (g.y.domain[0] < 0.0 && g.y.domain[1] > 0.0);
            const auto img = ccPaint (*chart);
            const auto& k = theme::themeOf (*chart);
            const auto rowOf = [&] (double tick) { return (int) std::round (g.plot.getY() + (float) g.y (tick)); };
            const auto solid = [&] (int row)
            {
                int filled = 0;

                for (int dx = 5; dx < 14; ++dx)
                    filled += rcDistance (img.getPixelAt ((int) g.plot.getX() + dx, row), k.panel) > 12 ? 1 : 0;

                return filled;
            };

            expectEquals (solid (rowOf (0.0)), 9, "the zero line is solid across nine pixels");
            const auto other = rowOf (g.yTicks.front());
            expect (solid (other) < 9, "an ordinary grid line has gaps");
        }
    }

    void nonFinite()
    {
        beginTest ("scatter data: Infinity and NaN are dropped like any non-number, nothing crashes");
        {
            const auto inf = juce::var (std::numeric_limits<double>::infinity());
            const auto nan = juce::var (std::numeric_limits<double>::quiet_NaN());
            const auto chart = scBuild (scProps ({ scSet ("A", { { 1, 2 }, { inf, 3 }, { 4, nan }, { 5, 6 } }) }));
            expectEquals ((int) chart->datasets()[0].points.size(), 2);
            expect (std::isfinite (chart->geometry().x.domain[1]) && std::isfinite (chart->geometry().y.domain[1]), "the domains stay finite");
            expect (ccPaint (*chart).isValid());
        }
    }

    void badElements()
    {
        beginTest ("scatter bad elements: data in a component slot is left out with a diagnostic; a component of the wrong type is accepted by the validator (spec 8.4) and left out by the chart");
        {
            const auto run = [&] (const juce::String& program, int datasets, int firstPoints, bool diagnosed)
            {
                auto registry = formtest::fmRegistry();
                formtest::FmTools tools;
                render::Panel panel (registry, {}, tools);
                panel.setSize (600, 600);
                panel.push (program);
                panel.end();
                panel.flushForTesting();
                auto* chart = dynamic_cast<ScatterChart*> (panel.reconciler().find ("root"));
                expect (chart != nullptr, program + ": root is still a ScatterChart");

                if (chart == nullptr)
                    return;

                expectEquals ((int) chart->datasets().size(), datasets, program + ": datasets kept");

                if (! chart->datasets().empty())
                    expectEquals ((int) chart->datasets()[0].points.size(), firstPoints, program + ": points kept");

                expect (! panel.diagnostics().empty() == diagnosed, program + (diagnosed ? ": the bad element is reported" : ": the validator accepts it (spec 8.4), so nothing is reported"));
                expect (ccPaint (*chart).isValid());
            };

            run ("root = ScatterChart([1, ScatterSeries(\"A\", [Point(1, 2)])])\n", 1, 1, true);
            run ("root = ScatterChart([ScatterSeries(\"A\", [Point(1, 2), \"x\", Point(3, 4)])])\n", 1, 2, true);
            run ("root = ScatterChart([Point(1, 2)])\n", 0, 0, false);
            run ("root = ScatterChart([ScatterSeries(\"A\", [Point(1, 2)]), Point(3, 4)])\n", 1, 1, false);
            run ("root = ScatterChart([ScatterSeries(\"A\", [Point(1, 2), ScatterSeries(\"x\", [])])])\n", 1, 1, false);
        }
    }

    void hoverKeyedByName()
    {
        beginTest ("scatter hover is keyed by dataset name, as the reference compares it (ScatterDots.tsx isHoveredDataset)");
        const auto a = scSet ("A", { { 10, 10 }, { 20, 40 } });
        const auto b = scSet ("B", { { 70, 80 }, { 90, 95 } });
        const auto chart = scBuild (scProps ({ a, b }));
        chart->hoverAt (chart->dotCentre (0, 1));
        expect (chart->pointOf (chart->hoverTarget()) == std::make_pair (0, 1), "A's second dot is hovered");

        chart->update ({ scProps ({ b, a }), {} }, RenderContext {});   // the datasets swap places
        expect (chart->pointOf (chart->hoverTarget()) == std::make_pair (1, 1), "the hover moved with A to dataset 1");
        expectWithinAbsoluteError (chart->opacityOf (1), 1.0f, 0.001f, "A is not dimmed");
        expectWithinAbsoluteError (chart->opacityOf (0), ScatterChart::dimmedOpacity, 0.001f, "B is");

        const auto twin = scBuild (scProps ({ a, scSet ("A", { { 50, 5 }, { 60, 30 } }) }));
        twin->hoverAt (twin->dotCentre (0, 0));
        expect (twin->hoverTarget().valid(), "a dot of the first A is hovered");
        expectWithinAbsoluteError (twin->opacityOf (1), 1.0f, 0.001f, "a dataset with the hovered one's name is not dimmed");
    }

    void hoverKeepsIndexForDuplicateNames()
    {
        beginTest ("scatter hover stays on its own dataset when names repeat or are empty (a re-parse must not jump to the first match)");

        for (const juce::String name : { "A", "" })
        {
            const auto first = scSet (name, { { 10, 10 }, { 20, 40 } });
            const auto second = scSet (name, { { 50, 5 }, { 60, 30 } });
            const auto chart = scBuild (scProps ({ first, second }));
            chart->hoverAt (chart->dotCentre (1, 1));
            expect (chart->pointOf (chart->hoverTarget()) == std::make_pair (1, 1), "\"" + name + "\": the second dataset's second dot is hovered");

            chart->update ({ scProps ({ first, second }), {} }, RenderContext {});   // a streamed chunk: the same data again
            expect (chart->pointOf (chart->hoverTarget()) == std::make_pair (1, 1), "\"" + name + "\": still on the second dataset after an update");

            const auto shorter = scSet (name, { { 50, 5 } });
            chart->update ({ scProps ({ first, shorter }), {} }, RenderContext {});   // its dot is gone: the hover goes with it, not to the first dataset
            expect (! chart->hoverTarget().valid(), "\"" + name + "\": a dot that is gone drops the hover");
        }
    }

    void hoveredPaintOpensNoLayers()
    {
        beginTest ("scatter paint: a hovered paint dims the other datasets in the dot colours, with no transparency layer (ScatterDots.tsx:46, 63-64)");
        juce::Array<juce::var> a, b;

        for (int i = 0; i < 100; ++i)
        {
            a.add (scPoint (i, (i * 7) % 31));
            b.add (scPoint (i, (i * 5) % 29));
        }

        const auto makeSet = [] (const juce::String& name, const juce::Array<juce::var>& pts)
        {
            auto* series = new lang::ComponentValue ("ScatterSeries", name);
            series->setProperty ("name", name);
            series->setProperty ("points", pts);
            return juce::var (series);
        };

        const auto chart = scBuild (scProps ({ makeSet ("A", a), makeSet ("B", b) }));
        chart->hoverAt (chart->dotCentre (0, 3));
        expectWithinAbsoluteError (chart->opacityOf (1), ScatterChart::dimmedOpacity, 0.001f, "B is dimmed");
        juce::Image img (juce::Image::ARGB, chart->getWidth(), chart->getHeight(), true);
        LayerSpy spy (img);
        juce::Graphics g (spy);
        const auto before = chart->geometryRuns();
        chart->paintEntireComponent (g, false);
        expectEquals (spy.layers, 0, "no layer per dot");
        expect (chart->geometryRuns() - before <= 2, "a hovered paint still builds the axes once: " + juce::String (chart->geometryRuns() - before));
    }

    //==================================================================================================================
    void registered()
    {
        beginTest ("scatterRegistered: ScatterChart, ScatterSeries and Point are standard components, the chart with a datasets slot");
        {
            render::ComponentRegistry registry;
            render::registerStandardComponents (registry);
            const auto spec = registry.librarySpec();
            const auto* chart = registry.find ("ScatterChart", spec);
            const auto* series = registry.find ("ScatterSeries", spec);
            const auto* point = registry.find ("Point", spec);
            expect (chart != nullptr && series != nullptr && point != nullptr, "all three are registered against the vendored schema");

            if (chart == nullptr || series == nullptr || point == nullptr)
                return;

            expect (chart->slots.contains ("datasets") && series->slots.isEmpty() && point->slots.isEmpty(), "ScatterSeries.points is data the chart reads, not a slot (R-C26)");
            expect (dynamic_cast<ScatterChart*> (chart->create().get()) != nullptr);
        }

        beginTest ("scatterPanel: one instance as datasets land, a dataset edit keeps the hidden state and the hover");
        {
            auto registry = formtest::fmRegistry();
            formtest::FmTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (600, 600);
            panel.push ("root = ScatterChart([a, b], \"X\", \"Y\")\n");
            panel.flushForTesting();
            auto* chart = dynamic_cast<ScatterChart*> (panel.reconciler().find ("root"));
            expect (chart != nullptr, "root is a ScatterChart");

            if (chart == nullptr)
                return;

            panel.push ("a = ScatterSeries(\"A\", [Point(1, 2), Point(3, 4)])\nb = ScatterSeries(\"B\", [Point(5, 6)])\n");
            panel.end();
            panel.flushForTesting();
            expect (dynamic_cast<ScatterChart*> (panel.reconciler().find ("root")) == chart, "the instance is kept as the datasets land");
            expectEquals ((int) chart->datasets().size(), 2);
            expectEquals ((int) chart->datasets()[0].points.size(), 2);
            expectEquals (chart->getNumChildComponents(), 2, "the two ScatterSeries parts are mounted");

            for (auto* c : chart->getChildren())
                expect (! c->isVisible(), "a ScatterSeries part draws nothing");

            expect (chart->toggleSeries (1));
            chart->hoverAt (chart->dotCentre (0, 1));
            expect (chart->pointOf (chart->hoverTarget()) == std::make_pair (0, 1));

            panel.beginPatch();
            panel.pushPatch ("a = ScatterSeries(\"A\", [Point(1, 2), Point(3, 4), Point(8, 9)])\n");
            panel.endPatch();
            panel.flushForTesting();
            expect (dynamic_cast<ScatterChart*> (panel.reconciler().find ("root")) == chart, "an edit keeps the same chart");
            expectEquals ((int) chart->datasets()[0].points.size(), 3);
            expect (chart->isHidden (1), "the hidden dataset stays hidden");
            expect (chart->hoverTarget().valid(), "and the hover stays");
            expectEquals ((int) panel.diagnostics().size(), 0);
        }
    }
};

static ScatterTests scatterTests;
