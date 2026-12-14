#include "ChartTestSupport.h"
#include "../FormTestHarness.h"

#include <openui_juce/components/charts/LineCharts.h>

#include <cmath>

// Milestone 5, Track 1, task 1.4 (MOO-949): LineChart and AreaChart against the reference
// (docs/plans/research/m5-reference-behaviour.md sections 2 and 3) and docs/plans/m5-rulings-charts.md R-C17 and R-C18.
// Paths are compared with the Task 1.1 curve builder (linePath, itself checked against d3 in "Chart core"). Charts are built
// straight from their props and painted into a juce::Image; the Panel test streams a program. No test opens a window.
namespace
{
    juce::var lnProps (juce::var labels, juce::var series, const juce::String& variant = {})
    {
        auto props = ccProps (labels, series);

        if (variant.isNotEmpty())
            props.getDynamicObject()->setProperty ("variant", variant);

        return props;
    }

    template <typename Chart>
    std::unique_ptr<Chart> lnBuild (const juce::var& props, int width)
    {
        auto chart = std::make_unique<Chart>();
        chart->update ({ props, {} }, RenderContext {});
        chart->setSize (width, chart->getPreferredHeight (width));
        return chart;
    }

    juce::var lnLabels (int n)
    {
        juce::Array<juce::var> a;

        for (int i = 0; i < n; ++i)
            a.add ("Cat " + juce::String (i));

        return a;
    }

    juce::var lnNull()  { return {}; }   // a void var is JSON null in a values list

    int lnSubpaths (const juce::Path& p)
    {
        int n = 0;
        juce::Path::Iterator it (p);

        while (it.next())
            n += it.elementType == juce::Path::Iterator::startNewSubPath ? 1 : 0;

        return n;
    }

    /** The y a value lands on, from the chart's own nice()d domain, computed independently of the chart. */
    double lnY (double value, double top, juce::Rectangle<float> plot, double lo = 0.0)
    {
        const LinearScale s = LinearScale { { lo, top }, { 0.0, 1.0 } }.nice();
        return LinearScale { s.domain, { plot.getBottom(), plot.getY() } } (value);
    }

    /** A d3 path string ("M10,80C26,55,...Z") flattened to command codes and numbers, to compare with a juce::Path. */
    std::vector<double> lnFlattenD3 (const juce::String& d)
    {
        std::vector<double> out;
        juce::String number;

        const auto flush = [&]
        {
            if (number.isNotEmpty())
                out.push_back (number.getDoubleValue());

            number.clear();
        };

        for (auto c : d)
        {
            if (juce::CharacterFunctions::isLetter (c))
            {
                flush();
                out.push_back ((double) c);
            }
            else if (c == ',')
                flush();
            else
                number += juce::String::charToString (c);
        }

        flush();
        return out;
    }

    /** runs[i], or an impossible range when the chart has fewer: a missing run fails the comparison instead of reading past the end. */
    std::pair<float, float> lnRun (const std::vector<std::pair<float, float>>& runs, size_t i)
    {
        return i < runs.size() ? runs[i] : std::pair { -1.0e9f, -1.0e9f };
    }

    std::vector<double> lnFlatten (const juce::Path& path)
    {
        std::vector<double> out;
        juce::Path::Iterator it (path);

        while (it.next())
        {
            switch (it.elementType)
            {
                case juce::Path::Iterator::startNewSubPath:  out.insert (out.end(), { (double) 'M', it.x1, it.y1 }); break;
                case juce::Path::Iterator::lineTo:           out.insert (out.end(), { (double) 'L', it.x1, it.y1 }); break;
                case juce::Path::Iterator::quadraticTo:      out.insert (out.end(), { (double) 'Q', it.x1, it.y1, it.x2, it.y2 }); break;
                case juce::Path::Iterator::cubicTo:          out.insert (out.end(), { (double) 'C', it.x1, it.y1, it.x2, it.y2, it.x3, it.y3 }); break;
                case juce::Path::Iterator::closePath:        out.push_back ((double) 'Z'); break;
            }
        }

        return out;
    }

    /** Mean distance of a small box from the ground colour: how strongly a translucent fill shows there. */
    double lnStrength (const juce::Image& img, juce::Rectangle<int> box, juce::Colour ground)
    {
        double sum = 0.0;

        for (int y = box.getY(); y < box.getBottom(); ++y)
            for (int x = box.getX(); x < box.getRight(); ++x)
            {
                const auto c = img.getPixelAt (x, y);
                sum += std::abs (c.getRed() - ground.getRed()) + std::abs (c.getGreen() - ground.getGreen()) + std::abs (c.getBlue() - ground.getBlue());
            }

        return sum / (double) std::max (1, box.getWidth() * box.getHeight());
    }
}

class LineChartTests final : public juce::UnitTest
{
public:
    LineChartTests() : juce::UnitTest ("Line charts", "render") {}

    void runTest() override
    {
        pointsAndCurves();
        gapsAndLonePoints();
        stackedAreaTops();
        areaGradient();
        hoverAndTooltip();
        painted();
        registered();
    }

private:
    //==================================================================================================================
    void pointsAndCurves()
    {
        beginTest ("lineGeometry: the point scale runs half a slot in from each edge, at 600 and 320");
        for (auto width : { 600, 320 })
            for (auto rows : { 2, 5, 12 })
            {
                juce::Array<juce::var> values;
                double top = 0.0;
                for (int i = 0; i < rows; ++i)
                {
                    values.add (3.0 + (i % 4) * 5.0);
                    top = std::max (top, 3.0 + (i % 4) * 5.0);
                }

                const auto chart = lnBuild<LineChart> (lnProps (lnLabels (rows), ccList ({ ccSeries ("A", values) })), width);
                const auto plot = chart->plotBounds();
                const auto slot = plot.getWidth() / (float) rows;
                const auto pts = chart->pointsFor (0);
                const auto label = juce::String (width) + "x" + juce::String (rows);
                expectEquals ((int) pts.size(), rows, label);
                expectWithinAbsoluteError (pts.front().x, (double) (plot.getX() + slot / 2.0f), 0.01, label + ": first point half a slot in");
                expectWithinAbsoluteError (pts.back().x, (double) (plot.getRight() - slot / 2.0f), 0.01, label + ": last point half a slot in");

                for (int i = 1; i < rows; ++i)
                    expectWithinAbsoluteError (pts[(size_t) i].x - pts[(size_t) i - 1].x, (double) (plot.getWidth() - slot) / (rows - 1), 0.01, label + ": even steps");

                for (int i = 0; i < rows; ++i)
                    expectWithinAbsoluteError (pts[(size_t) i].y, lnY (3.0 + (i % 4) * 5.0, top, plot), 0.01, label + ": y on the nice()d scale");
            }

        beginTest ("lineCurve: each variant draws the Task 1.1 path through those points (natural is monotoneX)");
        {
            const juce::StringArray names { "linear", "natural", "step", "" };
            const std::vector<Curve> curves { Curve::linear, Curve::monotoneX, Curve::step, Curve::monotoneX };

            for (size_t v = 0; v < curves.size(); ++v)
            {
                const auto chart = lnBuild<LineChart> (lnProps (lnLabels (5), ccList ({ ccSeries ("A", ccList ({ 4, 18, 7, 12, 3 })) }), names[(int) v]), 500);
                expect (chart->curve() == curves[v], "variant '" + names[(int) v] + "' picks its curve (default natural)");
                const auto want = linePath (chart->pointsFor (0), curves[v]);
                expectEquals (chart->edgePath (0).toString(), want.toString(), "the edge is linePath of the points: " + names[(int) v]);
                expect (! chart->edgePath (0).isEmpty());
            }

            const auto linear = lnBuild<LineChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ 1, 2, 3 })) }), "linear"), 400);
            const auto pts = linear->pointsFor (0);
            const auto linearEdge = linear->edgePath (0);   // the iterator keeps a reference, so not a temporary
            juce::Path::Iterator it (linearEdge);
            int lines = 0;

            while (it.next())
                if (it.elementType == juce::Path::Iterator::lineTo)
                {
                    ++lines;
                    expectWithinAbsoluteError ((double) it.x1, pts[(size_t) lines].x, 0.01, "a straight segment to each point");
                }

            expectEquals (lines, 2, "linear is two segments for three points");
            const auto step = lnBuild<LineChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ 1, 2, 3 })) }), "step"), 400);
            expect (lnSubpaths (step->edgePath (0)) == 1 && step->edgePath (0).getBounds().getHeight() > 0.0f, "step is one subpath");
        }

        beginTest ("lineHidden: a hidden series has no points and the scale follows the visible series (LineChart.tsx:102)");
        {
            const auto chart = lnBuild<LineChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ 1, 2, 3 })), ccSeries ("B", ccList ({ 40, 50, 60 })) })), 500);
            const auto ticks = chart->yTicks();
            chart->toggleSeries (1);
            expect (chart->pointsFor (1).empty(), "nothing to draw for a hidden series");
            expect (chart->yTicks().back() < ticks.back() && chart->yTicks().back() >= 3.0, "hiding B rescales to A alone");
            expectWithinAbsoluteError (chart->pointsFor (0)[1].y, lnY (2.0, 3.0, chart->plotBounds()), 0.01, "A now sits on its own scale");
            chart->toggleSeries (1);
            expect (chart->yTicks() == ticks, "showing B again restores the scale");
        }
    }

    //==================================================================================================================
    void gapsAndLonePoints()
    {
        beginTest ("lineGap: a missing value breaks the line into subpaths and is never interpolated");
        {
            const auto chart = lnBuild<LineChart> (lnProps (lnLabels (5), ccList ({ ccSeries ("A", ccList ({ 3, 5, lnNull(), 8, 6 })) }), "linear"), 500);
            const auto pts = chart->pointsFor (0);
            expect (isNullPoint (pts[2]) && ! isNullPoint (pts[1]) && ! isNullPoint (pts[3]), "only the missing value is a null point");
            expectEquals (lnSubpaths (chart->edgePath (0)), 2, "two runs, two subpaths");
            const auto b = chart->edgePath (0).getBounds();
            expect (b.getX() <= (float) pts[0].x + 0.01f && b.getRight() >= (float) pts[4].x - 0.01f);

            const auto short_ = lnBuild<LineChart> (lnProps (lnLabels (4), ccList ({ ccSeries ("A", ccList ({ 3, 5 })) }), "linear"), 500);
            expect (isNullPoint (short_->pointsFor (0)[2]) && isNullPoint (short_->pointsFor (0)[3]), "a short values list leaves the rest missing");
        }

        beginTest ("lineLone: a point with no present neighbour is a dot, and the chart paints it");
        {
            const auto chart = lnBuild<LineChart> (lnProps (lnLabels (5), ccList ({ ccSeries ("A", ccList ({ 3, lnNull(), 8, 6, lnNull() })) }), "linear"), 500);
            const auto lone = chart->lonePointRows (0);
            expect (lone == std::vector<int> { 0 }, "row 0 is alone; rows 2 and 3 are a run; row 4 is missing");

            const auto only = lnBuild<LineChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ lnNull(), 9, lnNull() })) })), 500);
            expect (only->lonePointRows (0) == std::vector<int> { 1 });
            expect (only->edgePath (0).isEmpty(), "no line through a single point");
            const auto p = only->pointsFor (0)[1];
            const auto img = ccPaint (*only);
            const auto ground = theme::themeOf (*only).panel;
            expect (! ccNear (img.getPixelAt ((int) p.x, (int) p.y), ground, 30), "the dot is drawn where the point is");

            const auto runs = lnBuild<LineChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ 1, 2, 3 })) })), 500);
            expect (runs->lonePointRows (0).empty(), "a full series has no lone points");
        }

        beginTest ("lineAllNull: an all-null series draws nothing, keeps the axis and does not throw");
        {
            const auto chart = lnBuild<LineChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ lnNull(), lnNull(), lnNull() })) })), 500);
            expect (chart->edgePath (0).isEmpty() && chart->lonePointRows (0).empty());
            expect (chart->yTicks().size() >= 2, "the axis stays sane");
            expect (! ccPaint (*chart).isNull());
        }
    }

    //==================================================================================================================
    void stackedAreaTops()
    {
        beginTest ("areaStacked: each series' top is the running total of the drawn series below it");
        {
            const auto chart = lnBuild<AreaChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ 1, 2, 3 })), ccSeries ("B", ccList ({ 4, 5, 6 })) }), "linear"), 500);
            expect (chart->isStackedArea(), "stacked by default");
            const auto plot = chart->plotBounds();
            const auto a = chart->pointsFor (0), b = chart->pointsFor (1);
            const double tops[] = { 5.0, 7.0, 9.0 };

            for (int i = 0; i < 3; ++i)
            {
                expectWithinAbsoluteError (a[(size_t) i].y, lnY (1.0 + i, 9.0, plot), 0.01, "A sits at its own value");
                expectWithinAbsoluteError (b[(size_t) i].y, lnY (tops[i], 9.0, plot), 0.01, "B sits at A + B");
            }

            expect (b[2].y >= plot.getY() - 0.01f, "the domain covers the biggest total");
            const auto ticks = chart->yTicks();

            const auto fillA = chart->areaFills (0), fillB = chart->areaFills (1);
            expectEquals ((int) fillA.size(), 1);
            expectEquals ((int) fillB.size(), 1);
            expectWithinAbsoluteError ((double) fillA[0].getBounds().getBottom(), lnY (0.0, 9.0, plot), 0.01, "the first fill goes down to the zero line");
            expectWithinAbsoluteError ((double) fillB[0].getBounds().getBottom(), std::max ({ a[0].y, a[1].y, a[2].y }), 0.01, "the next fill stops at the top of the one below");
            expectWithinAbsoluteError ((double) fillB[0].getBounds().getY(), b[2].y, 0.01, "and reaches its own top");

            chart->toggleSeries (0);
            const auto onlyB = chart->pointsFor (1);
            const auto after = chart->plotBounds();
            expectWithinAbsoluteError (onlyB[1].y, lnY (5.0, 6.0, after), 0.01, "hidden series are left out of the running total and the scale (AreaChart.tsx:128-134)");
            expect (chart->yTicks().back() < ticks.back() && chart->yTicks().back() >= 6.0, "hiding rescales to the visible totals");
            expectWithinAbsoluteError ((double) chart->areaFills (1)[0].getBounds().getBottom(), lnY (0.0, 6.0, after), 0.01, "B now rests on the zero line");
        }

        beginTest ("areaStacked: a missing value splits the run and the series below keeps its fill");
        {
            const auto chart = lnBuild<AreaChart> (lnProps (lnLabels (5), ccList ({ ccSeries ("A", ccList ({ 1, 1, 1, 1, 1 })), ccSeries ("B", ccList ({ 2, 2, lnNull(), 2, 2 })) }), "linear"), 500);
            expectEquals ((int) chart->areaFills (0).size(), 1);
            expectEquals ((int) chart->areaFills (1).size(), 1, "one unbroken path, clipped to its runs at paint (AreaSeries.tsx:86-105, 227-233)");
            expect (isNullPoint (chart->pointsFor (1)[2]) && ! isNullPoint (chart->pointsFor (0)[2]));
            expectEquals (lnSubpaths (chart->edgePath (1)), 1);
            const auto a = chart->pointsFor (0);
            const auto runs = chart->clipRuns (1);
            expectEquals ((int) runs.size(), 2, "two runs of B");
            expectWithinAbsoluteError (lnRun (runs, 0).first, (float) a[0].x, 0.01f);
            expectWithinAbsoluteError (lnRun (runs, 0).second, (float) a[1].x, 0.01f);
            expectWithinAbsoluteError (lnRun (runs, 1).first, (float) a[3].x, 0.01f);
            expectWithinAbsoluteError (lnRun (runs, 1).second, (float) a[4].x, 0.01f);
        }

        beginTest ("areaGap: natural draws one curve through every row (a missing value adds 0), clipped to the runs");
        {
            const auto chart = lnBuild<AreaChart> (lnProps (lnLabels (5), ccList ({ ccSeries ("A", ccList ({ 1, 1, 1, 1, 1 })), ccSeries ("B", ccList ({ 2, 2, lnNull(), 2, 2 })) }), "natural"), 500);
            const auto plot = chart->plotBounds();
            const auto a = chart->pointsFor (0);
            std::vector<juce::Point<double>> want;
            const double tops[] = { 3, 3, 1, 3, 3 };

            for (int r = 0; r < 5; ++r)
                want.push_back ({ a[(size_t) r].x, lnY (tops[r], 3.0, plot) });

            expectEquals (chart->edgePath (1).toString(), linePath (want, Curve::monotoneX).toString(), "the edge dips to the running total below at the gap and is clipped there");
        }

        beginTest ("areaGap: a lone natural point is a dot with no band; a lone step point is a half-slot band each side with no dot (AreaSeries.tsx:47-56)");
        {
            const auto lone = lnBuild<AreaChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ lnNull(), 4, lnNull() })) }), "natural"), 500);
            expect (lone->areaFills (0).empty(), "a lone point has no band to fill (fillsIn returns none without a run)");
            expect (lone->clipRuns (0).empty(), "and no run to clip to");
            expect (lone->lonePointRows (0) == std::vector<int> { 1 });

            const auto step = lnBuild<AreaChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ lnNull(), 4, lnNull() })) }), "step"), 500);
            const auto x = lnBuild<AreaChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ 1, 1, 1 })) }), "step"), 500)->pointsFor (0);
            const auto runs = step->clipRuns (0);
            expectEquals ((int) runs.size(), 1);
            expectWithinAbsoluteError (lnRun (runs, 0).first, (float) ((x[0].x + x[1].x) / 2.0), 0.01f, "half a slot to the left");
            expectWithinAbsoluteError (lnRun (runs, 0).second, (float) ((x[1].x + x[2].x) / 2.0), 0.01f, "and to the right");
            expect (step->lonePointRows (0).empty(), "and no dot");

            const auto first = lnBuild<AreaChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ 4, lnNull(), lnNull() })) }), "step"), 500);
            const auto edge = first->clipRuns (0);
            expectEquals ((int) edge.size(), 1);
            expectWithinAbsoluteError (lnRun (edge, 0).first, (float) x[0].x, 0.01f, "the first row has nothing to its left");
            expectWithinAbsoluteError (lnRun (edge, 0).second, (float) ((x[0].x + x[1].x) / 2.0), 0.01f);
        }

        beginTest ("areaGolden: the stacked fill (top edge, then the base reversed through the same curve) matches d3.area() for monotoneX and step");
        {
            // d3-shape 3.x: d3.area().x(i => x[i]).y0(i => base[i]).y1(i => top[i]).curve(curveMonotoneX / curveStep), run in node on these inputs
            const std::vector<juce::Point<double>> top { { 10, 80 }, { 60, 30 }, { 110, 55 }, { 160, 20 } };
            const std::vector<juce::Point<double>> base { { 10, 100 }, { 60, 70 }, { 110, 90 }, { 160, 60 } };
            const juce::String monotone = "M10,80C26.667,55,43.333,30,60,30C76.667,30,93.333,55,110,55C126.667,55,143.333,37.5,160,20L160,60C143.333,75,126.667,90,110,90C93.333,90,76.667,70,60,70C43.333,70,26.667,85,10,100Z";
            const juce::String step = "M10,80L35,80L35,30L85,30L85,55L135,55L135,20L160,20L160,60L135,60L135,90L85,90L85,70L35,70L35,100L10,100Z";

            for (const auto& [curveKind, d] : { std::pair { Curve::monotoneX, monotone }, std::pair { Curve::step, step } })
            {
                const auto got = lnFlatten (areaFillPath (top, base, curveKind));
                const auto want = lnFlattenD3 (d);
                expectEquals ((int) got.size(), (int) want.size(), "same commands and arguments");

                for (size_t i = 0; i < std::min (got.size(), want.size()); ++i)
                    expectWithinAbsoluteError (got[i], want[i], 0.0006, "element " + juce::String ((int) i));
            }
        }

        beginTest ("areaCurve: the edge is the Task 1.1 curve and the fill follows it down the base, for every variant");
        for (const auto* variant : { "linear", "natural", "step" })
        {
            const auto chart = lnBuild<AreaChart> (lnProps (lnLabels (5), ccList ({ ccSeries ("A", ccList ({ 4, 18, 7, 12, 3 })) }), variant), 500);
            const auto want = linePath (chart->pointsFor (0), chart->curve());
            expectEquals (chart->edgePath (0).toString(), want.toString(), juce::String (variant) + ": the area's edge");
            const auto fill = chart->areaFills (0)[0].getBounds();
            const auto edge = chart->edgePath (0).getBounds();
            expectWithinAbsoluteError ((double) fill.getY(), (double) edge.getY(), 0.01, juce::String (variant) + ": the fill reaches the edge's top");
            expectWithinAbsoluteError ((double) fill.getX(), (double) edge.getX(), 0.01);
            expectWithinAbsoluteError ((double) fill.getRight(), (double) edge.getRight(), 0.01);
        }

        beginTest ("areaNegative: a stack of negatives runs downward and the axis spans it");
        {
            const auto chart = lnBuild<AreaChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ -2, -3, -1 })), ccSeries ("B", ccList ({ -1, -1, -1 })) }), "linear"), 500);
            expect (chart->yTicks().front() <= -4.0 && chart->yTicks().back() >= 0.0, "the axis covers the running totals and zero");
            const auto a = chart->pointsFor (0), b = chart->pointsFor (1);
            expect (b[1].y > a[1].y && a[1].y > chart->plotBounds().getY(), "B hangs below A");
        }
    }

    //==================================================================================================================
    void areaGradient()
    {
        beginTest ("areaGradient: 0.6 opacity at 5% of the height fading to 0 at 95%");
        for (auto which : { theme::Theme::light, theme::Theme::dark })
        {
            theme::OpenUILookAndFeel look (which);
            const auto chart = lnBuild<AreaChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ 10, 10, 10 })) }), "linear"), 500);
            chart->setLookAndFeel (&look);
            const auto img = ccPaint (*chart);
            const auto ground = theme::themeOf (*chart).panel;
            const auto fill = chart->areaFills (0)[0].getBounds();
            const auto x = (int) fill.getCentreX() - 20;
            const auto at = [&] (double f) { return lnStrength (img, { x, (int) (fill.getY() + f * fill.getHeight()) - 1, 40, 3 }, ground); };
            expect (at (0.15) > at (0.85) + 8.0, "the fill is stronger near the top than near the bottom");
            expect (at (0.15) > at (0.50) && at (0.50) > at (0.85), "and fades steadily");
            expect (at (0.98) < at (0.15) / 3.0, "to almost nothing at the foot");

            // the peak: just under the stroke, at 5% of the box, the fill is series colour at 0.6 over the panel
            const auto want = ground.overlaidWith (chart->seriesColour (0).withAlpha (0.6f));
            const auto sample = img.getPixelAt (x + 20, (int) (fill.getY() + 0.05 * fill.getHeight()) + 3);
            const auto distance = std::abs (sample.getRed() - want.getRed()) + std::abs (sample.getGreen() - want.getGreen()) + std::abs (sample.getBlue() - want.getBlue());
            expect (distance <= 24, "0.6 at the top stop: got " + sample.toDisplayString (false) + ", want " + want.toDisplayString (false));
            chart->setLookAndFeel (nullptr);
        }
    }

    //==================================================================================================================
    void hoverAndTooltip()
    {
        beginTest ("lineHover: the nearest category to the pointer, a tooltip row per visible series");
        {
            const auto chart = lnBuild<LineChart> (lnProps (lnLabels (5), ccList ({ ccSeries ("Sales", ccList ({ 10, 2500, 3, 4, 5 })), ccSeries ("Costs", ccList ({ 1, 2 })) })), 600);
            const auto plot = chart->plotBounds();
            const auto pts = chart->pointsFor (0);

            for (int i = 0; i < 5; ++i)
            {
                chart->hoverAt ({ (float) pts[(size_t) i].x + 3.0f, plot.getCentreY() });
                expectEquals (chart->hoverTarget().index, i, "hovering beside point " + juce::String (i));
            }

            chart->hoverAt ({ plot.getX() + 1.0f, plot.getCentreY() });
            expectEquals (chart->hoverTarget().index, 0, "left of the first point is still the first");
            chart->hoverAt ({ plot.getRight() - 1.0f, plot.getCentreY() });
            expectEquals (chart->hoverTarget().index, 4);

            chart->hoverAt ({ (float) pts[1].x, plot.getCentreY() });
            const auto text = chart->tooltipText();
            expectEquals (text[0], juce::String ("Cat 1"));
            expect (text.size() >= 3 && text[1].contains ("Sales") && text[1].contains ("2,500") && text[2].contains ("Costs") && text[2].contains ("2"));
            chart->hoverAt ({ (float) pts[3].x, plot.getCentreY() });
            expect (chart->tooltipText()[2].contains ("No data"), "a missing value");
            chart->toggleSeries (1);
            expectEquals ((int) chart->tooltipText().size(), 2, "a hidden series has no row");
            chart->hoverAt ({ -5.0f, -5.0f });
            expect (! chart->hoverTarget().valid());
        }

        beginTest ("areaHover: the tooltip shows each series' own value, not the stacked total");
        {
            const auto chart = lnBuild<AreaChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ 1, 2, 3 })), ccSeries ("B", ccList ({ 4, 5, 6 })) })), 500);
            chart->hoverAt ({ (float) chart->pointsFor (0)[1].x, chart->plotBounds().getCentreY() });
            const auto text = chart->tooltipText();
            expect (text.size() >= 3 && text[1].contains ("2") && text[2].contains ("5") && ! text[2].contains ("7"));
        }

        beginTest ("lineHover: a one-category chart hovers its only point");
        {
            const auto chart = lnBuild<LineChart> (lnProps (lnLabels (1), ccList ({ ccSeries ("A", ccList ({ 4 })) })), 400);
            const auto plot = chart->plotBounds();
            expectWithinAbsoluteError (chart->pointsFor (0)[0].x, (double) plot.getCentreX(), 0.01, "centred");
            chart->hoverAt ({ plot.getCentreX() + 30.0f, plot.getCentreY() });
            expectEquals (chart->hoverTarget().index, 0);
        }
    }

    //==================================================================================================================
    void painted()
    {
        beginTest ("lineColours: one chart repaints in the colours of whichever theme is switched in, never a cached one");
        for (const bool area : { false, true })
        {
            theme::OpenUILookAndFeel light (theme::Theme::light), dark (theme::Theme::dark);
            const auto props = lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ 50, 50, 50 })) }), "linear");
            std::unique_ptr<LineAreaFrame> chart;

            if (area)
                chart = lnBuild<AreaChart> (props, 400);
            else
                chart = lnBuild<LineChart> (props, 400);

            juce::Array<juce::Colour> seen;

            for (auto* look : { &light, &dark, &light })
            {
                chart->setLookAndFeel (look);
                const auto img = ccPaint (*chart);
                const auto p = chart->pointsFor (0)[1];
                juce::Colour best;
                int bestDistance = 1 << 20;

                for (int dy = -2; dy <= 2; ++dy)
                {
                    const auto c = img.getPixelAt ((int) p.x + 25, (int) p.y + dy);
                    const auto want = chart->seriesColour (0);
                    const auto d = std::abs (c.getRed() - want.getRed()) + std::abs (c.getGreen() - want.getGreen()) + std::abs (c.getBlue() - want.getBlue());

                    if (d < bestDistance)
                    {
                        bestDistance = d;
                        best = c;
                    }
                }

                expect (bestDistance <= 3 * 24, juce::String (area ? "area" : "line") + ": the stroke wears series colour 0 of the theme now in force");
                seen.add (best);
            }

            expect (! ccNear (seen[0], seen[1], 4), "light and dark differ");
            expect (ccNear (seen[0], seen[2], 4), "switching back restores the first colours");
            chart->setLookAndFeel (nullptr);
        }

        beginTest ("lineMarks: high contrast draws a marker on every point, off the stroke; the plain theme only on lone points");
        {
            theme::OpenUILookAndFeel contrast (theme::Theme::highContrast), light (theme::Theme::light);
            const auto chart = lnBuild<LineChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ 10, 10, 10 })), ccSeries ("B", ccList ({ 20, 20, 20 })) }), "linear"), 500);

            // Probes two pixels above and below a point, inside the radius-3 marker but outside the 2 px stroke (half-width 1). The
            // control is the same two offsets halfway between two points, where only the line passes.
            const auto strength = [&] (int series, bool atPoint)
            {
                const auto img = ccPaint (*chart);
                const auto pts = chart->pointsFor (series);
                const auto x = (int) std::lround (atPoint ? pts[1].x : (pts[0].x + pts[1].x) / 2.0);
                const auto y = (int) std::lround (pts[1].y);
                const auto ground = theme::themeOf (*chart).panel;
                return std::max (lnStrength (img, { x, y - 3, 1, 1 }, ground), lnStrength (img, { x, y + 2, 1, 1 }, ground));
            };

            chart->setLookAndFeel (&light);
            expect (strength (1, true) < 8.0, "the plain theme draws only the line on a point that has neighbours");
            chart->setLookAndFeel (&contrast);
            expect (! chart->markIsPlain (1), "high contrast gives the second series a distinct mark");
            const auto control = strength (1, false);
            expect (control < 8.0, "beside the point the probes are bare ground");
            expect (strength (1, true) > control + 40.0, "and on the point the marker shows above or below the stroke");

            // Series 0 wears its own mark (frameMarkerPath): probe where that shape's arms are, which the stroke does not reach
            const auto armStrength = [&] (bool atPoint)
            {
                const auto img = ccPaint (*chart);
                const auto pts = chart->pointsFor (0);
                const auto x = (int) std::lround (atPoint ? pts[1].x : (pts[0].x + pts[1].x) / 2.0);
                const auto y = (int) std::lround (pts[1].y);
                const auto ground = theme::themeOf (*chart).panel;
                std::vector<juce::Point<int>> probes;

                switch (chart->seriesMark (0).marker)
                {
                    case theme::MarkerShape::cross:  probes = { { x - 2, y - 2 }, { x + 2, y - 2 }, { x - 2, y + 2 }, { x + 2, y + 2 } }; break;
                    case theme::MarkerShape::plus:   probes = { { x, y - 3 }, { x, y + 3 } }; break;
                    case theme::MarkerShape::circle:
                    case theme::MarkerShape::square:
                    case theme::MarkerShape::triangle:
                    case theme::MarkerShape::diamond: probes = { { x, y - 3 }, { x, y + 2 } }; break;
                }

                double best = 0.0;

                for (auto q : probes)
                    best = std::max (best, lnStrength (img, { q.x, q.y, 1, 1 }, ground));

                return best;
            };

            const auto armControl = armStrength (false);
            expect (armControl < 8.0, "beside series 0's point the arm probes are bare ground");
            expect (armStrength (true) > armControl + 20.0, "and on it the arm of series 0's own mark shows");

            chart->setLookAndFeel (nullptr);
        }

        beginTest ("lineActiveDot: the hovered point is an outer disc of radius 4 (the foreground token, bordered) with an inner dot of radius 2 in the series colour");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light);
            const auto chart = lnBuild<LineChart> (lnProps (lnLabels (3), ccList ({ ccSeries ("A", ccList ({ 10, 10, 10 })) }), "linear"), 500);
            chart->setLookAndFeel (&light);
            const auto p = chart->pointsFor (0)[1];
            const auto ground = theme::themeOf (*chart).panel;
            const auto before = ccPaint (*chart);
            chart->hoverAt ({ (float) p.x, chart->plotBounds().getBottom() - 2.0f });   // the tooltip follows the pointer, far from the dot at the top
            expectEquals (chart->hoverTarget().index, 1);
            const auto img = ccPaint (*chart);
            const int cx = (int) std::lround (p.x), cy = (int) std::lround (p.y);
            const auto colour = chart->seriesColour (0);
            const auto distance = [] (juce::Colour a, juce::Colour b) { return std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue()); };

            expect (distance (img.getPixelAt (cx, cy), colour) <= 30, "the middle is the series colour");
            expect (distance (img.getPixelAt (cx, cy - 3), ground) <= 30 && distance (img.getPixelAt (cx, cy - 3), colour) > 60, "between radius 2 and 4 it is the foreground token, not the series colour");
            expect (distance (img.getPixelAt (cx, cy - 4), before.getPixelAt (cx, cy - 4)) > 30, "a border rings the disc");
            expect (distance (img.getPixelAt (cx, cy - 7), ground) <= 10, "and nothing beyond it");
            chart->setLookAndFeel (nullptr);
        }
    }

    //==================================================================================================================
    void registered()
    {
        beginTest ("lineRegistered: LineChart and AreaChart are standard components with a series slot");
        {
            render::ComponentRegistry registry;
            render::registerStandardComponents (registry);
            const auto spec = registry.librarySpec();
            const auto* line = registry.find ("LineChart", spec);
            const auto* areaChart = registry.find ("AreaChart", spec);
            expect (line != nullptr && areaChart != nullptr, "both are registered against the vendored schema");

            if (line == nullptr || areaChart == nullptr)
                return;

            expect (line->slots.contains ("series") && areaChart->slots.contains ("series"));
            expect (dynamic_cast<LineChart*> (line->create().get()) != nullptr && dynamic_cast<AreaChart*> (areaChart->create().get()) != nullptr);
        }

        for (const juce::String name : { "LineChart", "AreaChart" })
        {
            beginTest ("linePanel: " + name + " keeps one instance as Series land, are edited and the hidden series stays hidden");
            auto registry = formtest::fmRegistry();
            formtest::FmTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (600, 600);
            panel.push ("root = " + name + "([\"A\", \"B\", \"C\"], [s1, s2], \"linear\")\n");
            panel.flushForTesting();
            auto* chart = dynamic_cast<LineAreaFrame*> (panel.reconciler().find ("root"));
            expect (chart != nullptr, "root is a " + name);

            if (chart == nullptr)
                return;

            panel.push ("s1 = Series(\"S1\", [1, 2, 3])\ns2 = Series(\"S2\", [3, 4, 5])\n");
            panel.end();
            panel.flushForTesting();
            expect (dynamic_cast<LineAreaFrame*> (panel.reconciler().find ("root")) == chart, "the chart instance is kept as the series land");
            expectEquals (chart->chartData().rows(), 3);
            expectEquals (chart->chartData().seriesCount(), 2, "both series are read once they land");
            expect (chart->curve() == Curve::linear);
            expectEquals ((int) chart->pointsFor (1).size(), 3);
            expectEquals (chart->getNumChildComponents(), 2, "the two Series parts are mounted");

            for (auto* c : chart->getChildren())
                expect (! c->isVisible(), "a Series part draws nothing");

            chart->toggleSeries (1);
            const auto plot = chart->plotBounds();
            chart->hoverAt ({ (float) chart->pointsFor (0)[1].x, plot.getCentreY() });
            expectEquals (chart->hoverTarget().index, 1);

            panel.beginPatch();
            panel.pushPatch ("s1 = Series(\"S1\", [5, 6, 7])\n");
            panel.endPatch();
            panel.flushForTesting();
            expect (dynamic_cast<LineAreaFrame*> (panel.reconciler().find ("root")) == chart, "an edit keeps the same chart");
            expect (chart->chartData().values[0][0].value_or (-1.0) == 5.0 && chart->chartData().values[0][2].value_or (-1.0) == 7.0, "the edited values are read");
            expect (chart->isHidden (1), "the hidden series stays hidden");
            expectEquals (chart->hoverTarget().index, 1, "and so does the hover");
            expectEquals (chart->getNumChildComponents(), 2);
            expectEquals ((int) panel.diagnostics().size(), 0);
        }
    }
};

static LineChartTests lineChartTests;
