#include "RoundChartSupport.h"
#include <openui_juce/components/charts/BarCharts.h>
#include <openui_juce/components/charts/LineCharts.h>

// Pre-merge round A (MOO-949), review I-1 and I-2: what a paint costs. A legend is built a few times per paint, never once per
// mark, series, row or legend entry; and dimming a mark or fading a legend entry opens no transparency layer (each one is an
// offscreen image the size of the clip). Everything paints into a juce::Image; no test opens a window.
namespace
{
    juce::var pcLabels (int n, const char* prefix = "Slice ")
    {
        juce::Array<juce::var> a;

        for (int i = 0; i < n; ++i)
            a.add (juce::String (prefix) + juce::String (i));

        return a;
    }

    juce::var pcEqual (int n, double v = 10.0)
    {
        juce::Array<juce::var> a;

        for (int i = 0; i < n; ++i)
            a.add (v);

        return a;
    }

    juce::var pcSeriesList (int count, int rows)
    {
        juce::Array<juce::var> a;

        for (int s = 0; s < count; ++s)
        {
            juce::Array<juce::var> values;

            for (int r = 0; r < rows; ++r)
                values.add ((double) (s + r + 1));

            a.add (ccSeries ("S" + juce::String (s), values));
        }

        return a;
    }

    juce::var pcCartesian (int seriesCount, int rows)
    {
        return ccProps (pcLabels (rows, "Cat "), pcSeriesList (seriesCount, rows));
    }
}

class ChartPaintCostTests final : public juce::UnitTest
{
public:
    ChartPaintCostTests() : juce::UnitTest ("Chart paint cost", "render") {}

    void runTest() override
    {
        legendBuilds();
        noLayersForDimming();
        layoutRunsOncePerChange();
    }

private:
    void layoutRunsOncePerChange()
    {
        beginTest ("layoutRunsOncePerChange: the base layout is worked out once per width and state, not once per mouse move, paint or hit test");

        const auto check = [&] (ChartFrame& c, const juce::String& name, juce::Point<float> where)
        {
            ccPaint (c);
            const auto before = c.layoutRuns();
            c.hoverAt (where);
            c.hoverAt (where + juce::Point<float> (7.0f, 0.0f));
            ccPaint (c);
            ccPaint (c);
            expect (c.layoutRuns() - before <= 1, name + ": " + juce::String (c.layoutRuns() - before) + " layouts for two moves and two paints");

            const auto afterToggle = c.layoutRuns();
            c.toggleSeries (1);
            ccPaint (c);
            ccPaint (c);
            expect (c.layoutRuns() - afterToggle <= 3, name + ": a legend click costs a few layouts, not one per call: " + juce::String (c.layoutRuns() - afterToggle));
        };

        auto bar = rcBuild<BarChart> (pcCartesian (5, 12), 600);
        check (*bar, "Bar", { 300.0f, 100.0f });
        auto line = rcBuild<LineChart> (pcCartesian (5, 12), 600);
        check (*line, "Line", { 300.0f, 100.0f });
        auto radar = rcBuild<RadarChart> (pcCartesian (5, 8), 600);
        check (*radar, "Radar", { 300.0f, 120.0f });
    }

    /** Legend builds a paint costs. Paint once to settle, then count one more (a first paint may also lay out). */
    int buildsOfAPaint (ChartFrame& c)
    {
        ccPaint (c);
        const auto before = c.legendBuilds();
        ccPaint (c);
        return c.legendBuilds() - before;
    }

    void legendBuilds()
    {
        beginTest ("legendBuilds: a paint builds the legend a few times, not once per slice, series or entry (50 of each)");
        constexpr int bound = 4;

        {
            const auto chart = rcBuild<PieChart> (rcProps (pcLabels (50), pcEqual (50)), 600);
            const auto n = buildsOfAPaint (*chart);
            expect (n <= bound, "Pie, 50 slices: " + juce::String (n) + " legend builds per paint");
        }
        {
            const auto chart = rcBuild<PieChart> (rcProps (pcLabels (50), pcEqual (50), "donut"), 600);
            chart->toggleSeries (3);
            const auto n = buildsOfAPaint (*chart);
            expect (n <= bound, "Pie, one hidden: " + juce::String (n));
        }
        {
            const auto chart = rcBuild<RadialChart> (rcProps (pcLabels (50), pcEqual (50)), 600);
            const auto n = buildsOfAPaint (*chart);
            expect (n <= bound, "Radial, 50 slices: " + juce::String (n));
        }
        {
            const auto chart = rcBuild<SingleStackedBarChart> (rcProps (pcLabels (50), pcEqual (50)), 600);
            const auto n = buildsOfAPaint (*chart);
            expect (n <= bound, "Single bar, 50 slices: " + juce::String (n));
        }
        {
            const auto chart = rcBuild<RadarChart> (pcCartesian (50, 12), 600);
            const auto n = buildsOfAPaint (*chart);
            expect (n <= bound, "Radar, 50 series: " + juce::String (n));
        }
        {
            const auto chart = rcBuild<BarChart> (pcCartesian (50, 12), 900);
            const auto n = buildsOfAPaint (*chart);
            expect (n <= bound, "Bar, 50 series: " + juce::String (n));
        }
        {
            const auto chart = rcBuild<AreaChart> (pcCartesian (50, 12), 900);
            chart->hoverAt ({ 300.0f, 100.0f });
            const auto n = buildsOfAPaint (*chart);
            expect (n <= bound, "Area, 50 series, hovered: " + juce::String (n));
        }
        {
            const auto chart = rcBuild<PieChart> (rcProps (pcLabels (50), pcEqual (50)), 600);
            ccPaint (*chart);
            const auto before = chart->legendBuilds();
            chart->hoverAt (chart->geometry().centre);
            expect (chart->legendBuilds() - before <= bound, "a mouse move builds the legend a few times: " + juce::String (chart->legendBuilds() - before));
        }
    }

    void noLayersForDimming()
    {
        beginTest ("noLayersForDimming: hovering one of ten marks dims the rest through their colour alpha, with no transparency layer");

        {
            const auto chart = rcBuild<PieChart> (rcProps (pcLabels (10), pcEqual (10)), 600);
            const auto g = chart->geometry();
            chart->hoverAt (rcAt (g.centre, g.outer * 0.7, 36.0 * 3 + 18.0));
            expectEquals (chart->hoverTarget().index, 3, "Pie: the pointer is on slice 3");
            expectEquals (ccLayers (*chart), 0, "Pie: no layer for a dimmed slice");
        }
        {
            const auto chart = rcBuild<PieChart> (rcProps (pcLabels (10), pcEqual (10), "donut"), 600);
            const auto g = chart->geometry();
            chart->hoverAt (rcAt (g.centre, g.outer * 0.95, 36.0 * 3 + 18.0));
            expectEquals (chart->hoverTarget().index, 3, "Donut: the pointer is on slice 3");
            expectEquals (ccLayers (*chart), 0, "Donut: no layer for a dimmed slice or its track");
        }
        {
            const auto chart = rcBuild<RadialChart> (rcProps (pcLabels (10), pcEqual (10)), 600);
            const auto g = chart->geometry();
            chart->hoverAt (rcAt (g.centre, g.minRadius + 3.5 * g.thickness, 45.0));
            expectEquals (chart->hoverTarget().index, 3, "Radial: the pointer is on bar 3");
            expectEquals (ccLayers (*chart), 0, "Radial: no layer for a dimmed bar");
        }
        {
            const auto chart = rcBuild<SingleStackedBarChart> (rcProps (pcLabels (10), pcEqual (10)), 600);
            chart->hoverAt (chart->segmentBounds (3).getCentre());
            expectEquals (chart->hoverTarget().index, 3, "Single bar: the pointer is on segment 3");
            expectEquals (ccLayers (*chart), 0, "Single bar: no layer for a dimmed segment");
        }

        beginTest ("noLayersForFadedLegend: a hidden legend entry is faded through its colour alpha, with no transparency layer");

        {
            const auto chart = rcBuild<PieChart> (rcProps (pcLabels (10), pcEqual (10)), 600);
            expect (chart->toggleSeries (0) && chart->toggleSeries (1));
            expectEquals (ccLayers (*chart), 0, "Pie legend: two hidden entries");
        }
        {
            const auto chart = rcBuild<BarChart> (pcCartesian (4, 5), 600);
            expect (chart->toggleSeries (1));
            expectEquals (ccLayers (*chart), 0, "Bar legend: a hidden entry");
        }

        beginTest ("dimmedColours: the dimmed slice is the same colour a layer at that opacity gave");
        {
            const auto chart = rcBuild<PieChart> (rcProps (pcLabels (10), pcEqual (10)), 600);
            const auto g = chart->geometry();
            const auto probe = rcAt (g.centre, g.outer * 0.7, 36.0 * 6 + 18.0);   // slice 6
            const auto plain = ccPaint (*chart).getPixelAt ((int) probe.x, (int) probe.y);
            chart->hoverAt (rcAt (g.centre, g.outer * 0.7, 36.0 * 3 + 18.0));
            const auto dimmed = ccPaint (*chart).getPixelAt ((int) probe.x, (int) probe.y);
            const auto ground = theme::themeOf (*chart).panel;
            const auto want = plain.interpolatedWith (ground, 1.0f - PieChart::dimmedOpacity);   // 0.4 of the slice over the ground
            expect (rcDistance (dimmed, want) <= 6.0, "the dimmed pixel is 0.4 of the colour over the ground: " + dimmed.toString() + " vs " + want.toString());
        }
    }
};

static ChartPaintCostTests chartPaintCostTests;
