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
        compositeCardChartUses180();
        totalsBuiltOncePerPaint();
        singleBarRestingShadows();
        highContrastDimmedPatternKeepsContrast();
    }

private:
    //==================================================================================================================
    // Pre-merge round B (MOO-949): I-3, RestingShadow adoption, N-1, N-3

    void compositeCardChartUses180()
    {
        beginTest ("compositeCardChartUses180: Area, Bar and Line take 180 in a composite card body and footer (CompositeCardBlock/index.tsx:33, :59-62), 296 outside a card");

        const auto heightIn = [] (ChartFrame& c, CardSlot slot)
        {
            RenderContext ctx;
            ctx.cardSlot = slot;
            c.update ({ pcCartesian (3, 4), {} }, ctx);
            return c.chartHeight();
        };

        BarChart bar;
        LineChart line;
        AreaChart area;
        HorizontalBarChart horizontal;

        for (auto* c : std::initializer_list<ChartFrame*> { &bar, &line, &area })
        {
            expectEquals (heightIn (*c, CardSlot::compositeBody), ChartFrame::compositeHeight, "body");
            expectEquals (heightIn (*c, CardSlot::compositeFooter), ChartFrame::compositeHeight, "footer");
            expectEquals (heightIn (*c, CardSlot::none), ChartFrame::defaultHeight, "outside a card");
        }

        expectEquals (ChartFrame::compositeHeight, 180);
        expectEquals (ChartFrame::defaultHeight, 296);
        expectEquals (heightIn (horizontal, CardSlot::compositeFooter), ChartFrame::defaultHeight, "the horizontal bar chart keeps its own height in both slots");
        expectEquals (heightIn (horizontal, CardSlot::compositeBody), ChartFrame::defaultHeight);
    }

    void totalsBuiltOncePerPaint()
    {
        beginTest ("totalsBuiltOncePerPaint: the visible totals are found a few times per paint or hit test, never once per slice (50 slices)");
        constexpr int bound = 6;

        const auto check = [&] (SliceFrame& c, const juce::String& name, juce::Point<float> where)
        {
            ccPaint (c);
            const auto before = c.totalsBuilds();
            ccPaint (c);
            c.hoverAt (where);
            ccPaint (c);
            const auto n = c.totalsBuilds() - before;
            expect (n <= 2 * bound, name + ": " + juce::String (n) + " totals for two paints and a hover");
        };

        auto pie = rcBuild<PieChart> (rcProps (pcLabels (50), pcEqual (50)), 600);
        check (*pie, "Pie", pie->geometry().centre);
        auto radial = rcBuild<RadialChart> (rcProps (pcLabels (50), pcEqual (50)), 600);
        check (*radial, "Radial", radial->geometry().centre);
        auto single = rcBuild<SingleStackedBarChart> (rcProps (pcLabels (50), pcEqual (50)), 600);
        check (*single, "Single bar", single->segmentBounds (10).getCentre());
    }

    void singleBarRestingShadows()
    {
        beginTest ("singleBarRestingShadows: the track and the segments carry the shadow-s resting shadow in light and dark, none in high contrast, and no transparency layer");

        for (auto which : { theme::Theme::light, theme::Theme::dark, theme::Theme::highContrast })
        {
            theme::OpenUILookAndFeel look (which);
            auto chart = rcBuild<SingleStackedBarChart> (rcProps (pcLabels (3), pcEqual (3)), 600);
            chart->setLookAndFeel (&look);
            chart->setSize (600, chart->getPreferredHeight (600));
            const auto img = ccPaint (*chart);
            const auto k = theme::tokensFor (which);
            const auto name = juce::String (which == theme::Theme::light ? "light" : which == theme::Theme::dark ? "dark" : "high contrast");
            const auto track = chart->trackBounds();
            const auto segment = chart->segmentBounds (1);

            double below = 0.0, inside = 0.0;

            for (int dy = 0; dy <= 4; ++dy)   // under the track, over the panel; under a segment, over the track's ground (inside its clip)
            {
                below = std::max (below, rcDistance (img.getPixelAt ((int) track.getCentreX(), (int) track.getBottom() + dy), k.panel));
                inside = std::max (inside, rcDistance (img.getPixelAt ((int) segment.getCentreX(), (int) segment.getBottom() + std::max (dy, 1) - 1), k.ground));
            }

            if (which == theme::Theme::highContrast)
            {
                expect (below <= 1.0, name + ": no track shadow: " + juce::String (below));
                expect (inside <= 1.0, name + ": no segment shadow: " + juce::String (inside));
            }
            else
            {
                // the dark set is near black (display) at 0.06 to 0.10 over a near black panel: under one level, so only light is measurable
                const auto want = which == theme::Theme::light ? 3.0 : 0.0;
                expect (below >= want, name + ": a track shadow under the track: " + juce::String (below));
                expect (inside >= want, name + ": a segment shadow in the padding under a segment: " + juce::String (inside));
            }

            expectEquals (ccLayers (*chart), 0, name + ": the shadows open no transparency layer");
            chart->hoverAt (segment.getCentre());

            if (which != theme::Theme::highContrast)   // high contrast layers its dimmed patterned marks (N-1)
                expectEquals (ccLayers (*chart), 0, name + ": nor does a hovered paint");
            chart->setLookAndFeel (nullptr);
        }
    }

    void highContrastDimmedPatternKeepsContrast()
    {
        beginTest ("highContrastDimmedPatternKeepsContrast: in high contrast a dimmed slice keeps the layer's pattern contrast (alpha), not alpha squared");

        theme::OpenUILookAndFeel contrast (theme::Theme::highContrast);
        auto chart = rcBuild<PieChart> (rcProps (pcLabels (10), pcEqual (10)), 600);
        chart->setLookAndFeel (&contrast);
        chart->setSize (600, chart->getPreferredHeight (600));
        const auto g = chart->geometry();
        const auto panel = theme::tokensFor (theme::Theme::highContrast).panel;

        // the spread of "how far from the panel" over a patch of slice 6: the pattern's tiles are panel coloured, the fill is not
        const auto spread = [&] (const juce::Image& img)
        {
            double lo = 1.0e9, hi = 0.0;

            for (int i = 0; i < 14; ++i)
                for (int j = 0; j < 14; ++j)
                {
                    const auto p = rcAt (g.centre, g.outer * (0.45 + 0.04 * i), 36.0 * 6 + 8.0 + 1.5 * j);
                    const auto d = rcDistance (img.getPixelAt ((int) p.x, (int) p.y), panel);
                    lo = std::min (lo, d);
                    hi = std::max (hi, d);
                }

            return hi - lo;
        };

        const auto plain = spread (ccPaint (*chart));
        chart->hoverAt (rcAt (g.centre, g.outer * 0.7, 36.0 * 3 + 18.0));
        const auto dimmed = spread (ccPaint (*chart));
        expect (plain > 60.0, "the patch shows a pattern when plain: " + juce::String (plain));
        expect (dimmed >= 0.3 * plain, "dimmed pattern contrast " + juce::String (dimmed) + " against " + juce::String (plain) + " plain: a layer gives 0.4, alpha squared 0.16");
        chart->setLookAndFeel (nullptr);
    }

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
