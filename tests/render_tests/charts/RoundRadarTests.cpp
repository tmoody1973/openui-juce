#include "RoundChartSupport.h"
#include <openui_juce/components/charts/ChartFrameParts.h>

// Radar tests (task 1.5, MOO-949), split from the original RoundChartTests.cpp to stay under 800 lines.
class RoundRadarTests final : public juce::UnitTest
{
public:
    RoundRadarTests() : juce::UnitTest ("Round charts radar", "render") {}

    void runTest() override
    {
        radarGeometry();
        radarLabels();
        radarSeries();
        radarTheme();
        wrapCut();
    }

private:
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

        // charts.css: .openui-radar-chart-active-dot-outer { fill: foreground; stroke: border-default; stroke-width: 1 }. --openui-foreground is the
        // surface colour (the tooltip background), so the project maps it to `panel`; border-default is the faint `border` token, not the ink.
        beginTest ("radar: the active dot is a panel disc with a 1 px border ring at radius 4 around a series-coloured centre (charts.css .openui-radar-chart-active-dot-outer)");
        {
            const auto chart = rcBuild<RadarChart> (radarProps (rcStrings ({ "N", "E", "S", "W" }), ccList ({ ccSeries ("A", rcNumbers ({ 10, 20, 30, 40 })) })), 600);
            const auto& k = theme::themeOf (*chart);
            expect (rcDistance (k.ink, k.border) > 40.0, "the test needs the ink to differ from the border token");
            expect (rcDistance (k.border, k.panel) > 12.0, "and the border to differ from the panel");
            const auto v = chart->vertex (0, 2);
            expect (v.has_value());

            if (! v)
                return;

            chart->hoverAt ({ v->x, v->y + 2.0f });
            expectEquals (chart->hoverTarget().index, 2);
            const auto img = ccPaint (*chart);
            double bestBorder = 1.0e9, bestInk = 1.0e9;

            for (float dx = 3.5f; dx <= 4.5f; dx += 0.25f)
            {
                const auto px = img.getPixelAt ((int) std::floor (v->x + dx), (int) std::floor (v->y));
                bestBorder = std::min (bestBorder, rcDistance (px, k.border));
                bestInk = std::min (bestInk, rcDistance (px, k.ink));
            }

            expect (bestBorder <= 0.5 * rcDistance (k.border, k.panel), "the 1 px ring is the border colour on its best pixel, got distance " + juce::String (bestBorder));
            expect (bestInk > 0.5 * rcDistance (k.ink, k.panel), "it is not the ink: that stroke belongs to the vertex dots");
            expect (rcDistance (img.getPixelAt ((int) std::floor (v->x + 2.9f), (int) std::floor (v->y)), k.panel) <= 8.0, "between the ring and the centre is the panel disc");
            expect (rcDistance (img.getPixelAt ((int) v->x, (int) v->y), chart->seriesColour (0)) <= 24.0, "inside is the series colour");
        }

        // RadarSeries.tsx:15-22, 52-60 and charts.css .openui-radar-chart-dot { stroke: foreground; stroke-width: 1.5 }: a lone vertex is a dot of r 4 with a
        // 1.5 px ring in the surface colour. On the panel the ring cannot be seen against the ground, but it eats into the series disc: the disc the colour
        // fills is r 4 - 0.75 = 3.25 (area 33.2) where a 1 px ring leaves r 3.5 (area 38.5).
        beginTest ("radar: a lone vertex dot has a 1.5 px panel ring (RadarSeries.tsx:15-22, charts.css .openui-radar-chart-dot)");
        {
            juce::Array<juce::var> lone { 5, juce::var(), 7, juce::var() };
            const auto chart = rcBuild<RadarChart> (radarProps (rcStrings ({ "N", "E", "S", "W" }), ccList ({ ccSeries ("A", lone) })), 600);
            expect (chart->runsOf (0) == std::vector<std::vector<int>> { { 2 }, { 0 } }, "two lone vertices");
            const auto v = chart->vertex (0, 2);
            expect (v.has_value());

            if (! v)
                return;

            const auto img = ccPaint (*chart);
            const auto& k = theme::themeOf (*chart);
            const auto colour = chart->seriesColour (0);
            const auto full = rcDistance (colour, k.panel);
            expect (full > 40.0, "the test needs the series colour to differ from the panel");
            double area = 0.0;

            for (int y = (int) v->y - 6; y <= (int) v->y + 6; ++y)
                for (int x = (int) v->x - 6; x <= (int) v->x + 6; ++x)
                    if (std::hypot ((double) x + 0.5 - v->x, (double) y + 0.5 - v->y) <= 4.6)
                        area += std::clamp (1.0 - rcDistance (img.getPixelAt (x, y), colour) / full, 0.0, 1.0);

            expect (area < 36.0, "the series colour fills a disc of r 3.25 (area 33), not r 3.5 (area 38.5): got " + juce::String (area));
            expect (area > 28.0, "and it is there: got " + juce::String (area));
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
        // Task 1.5 review: the grid is drawn in the border token, and in high contrast that token is a dark grey chosen for 3:1 non-text contrast
        // against the panel, so every ring and spoke has to land on the page in that colour at full strength, not a faint tint of it.
        beginTest ("radar high contrast: all five rings and the spokes are drawn in the high contrast border colour, at least 3:1 against the panel");
        {
            theme::OpenUILookAndFeel contrast (theme::Theme::highContrast);
            const auto chart = rcBuild<RadarChart> (radarProps (rcStrings ({ "N", "E", "S", "W" }), ccList ({ ccSeries ("A", rcNumbers ({ 1, 1, 1, 1 })) })), 600);
            chart->setLookAndFeel (&contrast);
            const auto& k = theme::themeOf (*chart);
            expect (formtest::fmContrast (k.border, k.panel) >= 3.0, "the border token is 3:1 against the panel in high contrast: " + juce::String (formtest::fmContrast (k.border, k.panel)));
            const auto img = ccPaint (*chart);
            const auto c = chart->centre();
            const auto rings = chart->ringRadii();
            expectEquals ((int) rings.size(), 5);

            for (size_t i = 0; i < rings.size(); ++i)
            {
                // the middle of the edge between axis 0 (up) and axis 1 (right): off the spokes, on the ring only
                const auto a0 = RadarChart::axisAngle (0, 4), a1 = RadarChart::axisAngle (1, 4);
                const auto mid = juce::Point<float> (c.x + rings[i] * (float) (std::cos (a0) + std::cos (a1)) / 2.0f, c.y + rings[i] * (float) (std::sin (a0) + std::sin (a1)) / 2.0f);
                double best = 1.0e9;

                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        best = std::min (best, rcDistance (img.getPixelAt ((int) std::floor (mid.x) + dx, (int) std::floor (mid.y) + dy), k.border));

                expect (best <= 0.5 * rcDistance (k.border, k.panel), "ring " + juce::String ((int) i) + " reaches the border colour on its best pixel, distance " + juce::String (best));
            }

            const auto spoke = juce::Point<float> (c.x, c.y - 0.5f * rings[4]);   // axis 0 runs straight up
            double bestSpoke = 1.0e9;

            for (int dx = -1; dx <= 1; ++dx)
                bestSpoke = std::min (bestSpoke, rcDistance (img.getPixelAt ((int) std::floor (spoke.x) + dx, (int) std::floor (spoke.y)), k.border));

            expect (bestSpoke <= 0.5 * rcDistance (k.border, k.panel), "the spoke too, distance " + juce::String (bestSpoke));
            chart->setLookAndFeel (nullptr);
        }

    }

    //==================================================================================================================
    void wrapCut()
    {
        beginTest ("rndWrap: an over-long word is cut at the longest prefix that fits, never less than one character (labelWrap.ts wrapLabelLines)");
        const auto font = chartLabelFont();
        const auto width = [&] (const juce::String& t) { return frameparts::frameTextWidth (font, t); };
        const auto text = [] (const juce::StringArray& lines)
        {
            juce::StringArray quoted;

            for (const auto& l : lines)
                quoted.add ("[" + l + "]");

            return quoted.joinIntoString (" ");
        };

        const juce::String word = "wwwwwww";
        const auto exact = width ("wwww");
        expectEquals (text (rndWrap (word, exact, 4, font)), juce::String ("[wwww] [www]"), "room for exactly four characters: the cut is after the fourth");
        expectEquals (text (rndWrap (word, exact - 0.01f, 4, font)), juce::String ("[www] [www] [w]"), "a hair under four: after the third");
        expectEquals (text (rndWrap (word, width (word), 4, font)), juce::String ("[wwwwwww]"), "a word that fits is not cut");
        expectEquals (text (rndWrap (juce::String ("abc"), 0.1f, 4, font)), juce::String ("[a] [b] [c]"), "narrower than one character: one character a line, so the loop ends");
        expectEquals (rndWrap ({}, 100.0f, 3, font).size(), 0, "empty input gives no lines");
        expectEquals (rndWrap ("   ", 100.0f, 3, font).size(), 0, "only spaces gives no lines");
    }
};

static RoundRadarTests roundRadarTests;
