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
        highContrastLayersPerPaint();
        highContrastDimmedPatternKeepsContrastEverywhere();
    }

private:
    /** Pre-merge round C (MOO-949), B-1 and B-2: in high contrast a dimmed patterned mark shares one layer per paint, however many marks
        there are; light and dark open none. A per-mark layer gives the same pixels, so only a layer count can pin it. */
    void highContrastLayersPerPaint()
    {
        beginTest ("highContrastLayersPerPaint: a hovered paint of 10 marks opens exactly 1 layer in high contrast, 0 in light and dark; a legend with 9 hidden marked entries opens at most 1");

        theme::OpenUILookAndFeel light (theme::Theme::light), dark (theme::Theme::dark), contrast (theme::Theme::highContrast);
        const auto props = rcProps (pcLabels (10), pcEqual (10));

        for (auto* look : { &light, &dark, &contrast })
        {
            const auto want = look == &contrast ? 1 : 0;
            const auto name = juce::String (look == &light ? "light" : look == &dark ? "dark" : "high contrast");

            {
                auto chart = rcBuild<PieChart> (props, 600);
                chart->setLookAndFeel (look);
                chart->setSize (600, chart->getPreferredHeight (600));
                const auto g = chart->geometry();
                chart->hoverAt (rcAt (g.centre, g.outer * 0.7, 36.0 * 3 + 18.0));
                expectEquals (chart->hoverTarget().index, 3, name + " Pie: the hover landed");
                expectEquals (ccLayers (*chart), want, name + " Pie");
                chart->setLookAndFeel (nullptr);
            }
            {
                auto chart = rcBuild<RadialChart> (props, 600);
                chart->setLookAndFeel (look);
                chart->setSize (600, chart->getPreferredHeight (600));
                const auto g = chart->geometry();
                chart->hoverAt (rcAt (g.centre, g.minRadius + 3.5 * g.thickness, 45.0));
                expectEquals (chart->hoverTarget().index, 3, name + " Radial: the hover landed");
                expectEquals (ccLayers (*chart), want, name + " Radial");
                chart->setLookAndFeel (nullptr);
            }
            {
                auto chart = rcBuild<SingleStackedBarChart> (props, 600);
                chart->setLookAndFeel (look);
                chart->setSize (600, chart->getPreferredHeight (600));
                chart->hoverAt (chart->segmentBounds (3).getCentre());
                expectEquals (chart->hoverTarget().index, 3, name + " Single bar: the hover landed");
                expectEquals (ccLayers (*chart), want, name + " Single bar");
                chart->setLookAndFeel (nullptr);
            }
            {
                auto chart = rcBuild<PieChart> (props, 600);
                chart->setLookAndFeel (look);
                chart->setSize (600, chart->getPreferredHeight (600));

                for (int i = 0; i < 9; ++i)
                    expect (chart->toggleSeries (i));

                const auto layers = ccLayers (*chart);
                expect (layers <= 1, name + " legend: " + juce::String (layers) + " layers for 9 hidden entries");
                expectEquals (layers, look == &contrast ? 1 : 0, name + " legend, exactly");
                chart->setLookAndFeel (nullptr);
            }
        }
    }

    /** The largest difference between two pixels of `img` inside `area` (a 1 px grid), a colour-free measure of a pattern's contrast. */
    static double pcSpread (const juce::Image& img, juce::Rectangle<int> area, const std::function<bool (int, int)>& inside, juce::Colour panel)
    {
        double lo = 1.0e9, hi = 0.0;

        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
                if (inside (x, y))
                {
                    const auto d = rcDistance (img.getPixelAt (x, y), panel);
                    lo = std::min (lo, d);
                    hi = std::max (hi, d);
                }

        return hi - lo;
    }

    void highContrastDimmedPatternKeepsContrastEverywhere()
    {
        beginTest ("highContrastDimmedPatternKeepsContrastEverywhere: Radial bars, single-bar segments and a hidden legend swatch keep alpha, not alpha squared, of their pattern contrast");

        theme::OpenUILookAndFeel contrast (theme::Theme::highContrast);
        const auto panel = theme::tokensFor (theme::Theme::highContrast).panel;
        const auto props = rcProps (pcLabels (10), pcEqual (10));

        {
            auto chart = rcBuild<RadialChart> (props, 600);
            chart->setLookAndFeel (&contrast);
            chart->setSize (600, chart->getPreferredHeight (600));
            const auto g = chart->geometry();
            const auto path = chart->barPath (6);
            const auto area = path.getBounds().toNearestInt();
            chart->hoverAt (rcAt (g.centre, g.minRadius + 3.5 * g.thickness, 45.0));
            expectEquals (chart->hoverTarget().index, 3, "Radial: the hover landed");
            const auto tip = chart->tooltipBounds().expanded (2);
            // well inside the bar (no anti-aliased edge) and clear of the tooltip, which paints over whatever is under it
            const auto inside = [&] (int x, int y)
            {
                return ! tip.contains (x, y) && path.contains ((float) x + 0.5f, (float) y + 0.5f) && path.contains ((float) x + 2.5f, (float) y + 2.5f)
                       && path.contains ((float) x - 1.5f, (float) y - 1.5f);
            };
            chart->hoverAt ({ -1.0f, -1.0f });
            const auto plain = pcSpread (ccPaint (*chart), area, inside, panel);
            chart->hoverAt (rcAt (g.centre, g.minRadius + 3.5 * g.thickness, 45.0));
            const auto dimmed = pcSpread (ccPaint (*chart), area, inside, panel);
            expect (plain > 60.0, "Radial: the bar shows a pattern when plain: " + juce::String (plain));
            logMessage ("Radial plain " + juce::String (plain) + " dimmed " + juce::String (dimmed));
            expect (dimmed >= 0.3 * plain, "Radial: dimmed " + juce::String (dimmed) + " against " + juce::String (plain));
            chart->setLookAndFeel (nullptr);
        }
        {
            auto chart = rcBuild<SingleStackedBarChart> (props, 600);
            chart->setLookAndFeel (&contrast);
            chart->setSize (600, chart->getPreferredHeight (600));
            const auto box = chart->segmentBounds (6);
            const auto area = box.toNearestInt().reduced (2);
            const auto line = chart->segmentLineBounds (6).toNearestInt().expanded (0, 1);
            const auto inside = [&] (int x, int y) { return ! line.contains (x, y); };   // not the 1 px middle line
            const auto plain = pcSpread (ccPaint (*chart), area, inside, panel);
            chart->hoverAt (chart->segmentBounds (3).getCentre());
            expectEquals (chart->hoverTarget().index, 3, "Single bar: the hover landed");
            const auto dimmed = pcSpread (ccPaint (*chart), area, inside, panel);
            expect (plain > 60.0, "Single bar: the segment shows a pattern when plain: " + juce::String (plain));
            logMessage ("Single bar plain " + juce::String (plain) + " dimmed " + juce::String (dimmed));
            expect (dimmed >= 0.4 * plain, "Single bar (alpha 0.5: a layer keeps 0.5, alpha squared 0.25): dimmed " + juce::String (dimmed) + " against " + juce::String (plain));
            chart->setLookAndFeel (nullptr);
        }
        {
            // A hidden marked swatch must read as the plain one composited at the hidden opacity over the panel: what one layer gives. Drawn
            // at alpha piece by piece, the marker's ring and its overlap with the line read alpha squared and miss by a lot. The opacity
            // is read from the line itself, so the test does not name it. Every visible entry is tried: some markers have no ring.
            auto chart = rcBuild<PieChart> (props, 600);
            chart->setLookAndFeel (&contrast);
            chart->setSize (600, chart->getPreferredHeight (600));
            double worst = 0.0;

            for (int i = 0; i < 5; ++i)
            {
                const auto r = chart->legendEntryBounds (i);   // the stacked legend shows the first few entries
                expect (! r.isEmpty());
                const auto swatch = juce::Rectangle<int> (r.getX() + 8, r.getY() + 4, 18, r.getHeight() - 8);   // the stacked row's padding; frameMarkedSwatch wide
                const auto plainImg = ccPaint (*chart);
                expect (chart->toggleSeries (i));
                const auto dimmedImg = ccPaint (*chart);
                expect (chart->toggleSeries (i));   // back to shown

                const auto y = swatch.getCentreY();
                const auto lineP = plainImg.getPixelAt (swatch.getX() + 1, y), lineD = dimmedImg.getPixelAt (swatch.getX() + 1, y);
                const auto spread = (double) (panel.getRed() - lineP.getRed());
                expect (std::abs (spread) > 40.0, "legend: the line shows when plain");
                const auto opacity = std::abs (spread) > 1.0 ? (double) (panel.getRed() - lineD.getRed()) / spread : 1.0;

                for (int py = swatch.getY(); py < swatch.getBottom(); ++py)
                    for (int px = swatch.getX(); px < swatch.getRight(); ++px)
                    {
                        const auto want = plainImg.getPixelAt (px, py).interpolatedWith (panel, (float) (1.0 - opacity));
                        worst = std::max (worst, rcDistance (dimmedImg.getPixelAt (px, py), want));
                    }
            }

            logMessage ("legend worst pixel error against the layer's result: " + juce::String (worst));
            expect (worst <= 12.0, "legend: a hidden marked swatch is the plain one at the hidden opacity: worst error " + juce::String (worst));
            chart->setLookAndFeel (nullptr);
        }
    }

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
            expect (c.hoverTarget().valid(), name + ": the hover landed on a mark");
            ccPaint (c);
            const auto n = c.totalsBuilds() - before;
            expect (n <= 2 * bound, name + ": " + juce::String (n) + " totals for two paints and a hover");
        };

        // each hover must land on a real mark, so the tooltip path (the percentage text) is measured too
        auto pie = rcBuild<PieChart> (rcProps (pcLabels (50), pcEqual (50)), 600);
        const auto pg = pie->geometry();
        check (*pie, "Pie", rcAt (pg.centre, pg.outer * 0.7, 3.6));   // slice 0 of 50 spans 0 to 7.2 degrees
        auto radial = rcBuild<RadialChart> (rcProps (pcLabels (20), pcEqual (20)), 600);   // 50 bars would be under 2 px thick
        const auto rg = radial->geometry();
        check (*radial, "Radial", rcAt (rg.centre, rg.minRadius + 0.5 * rg.thickness, 45.0));   // bar 0, a full sweep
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
