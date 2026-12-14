#include "RoundChartSupport.h"

// Radial and single bar tests (task 1.5, MOO-949), split from the original RoundChartTests.cpp to stay under 800 lines.
class RoundRadialBarTests final : public juce::UnitTest
{
public:
    RoundRadialBarTests() : juce::UnitTest ("Round charts radial and single bar", "render") {}

    void runTest() override
    {
        radialChart();
        singleBar();
    }

private:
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
            expect (! ccPaint (*zero).isNull());
            expectEquals (zero->legendValue (0), juce::String ("0.0%"));
            expect (std::isfinite (zero->geometry().thickness) && std::isfinite (zero->geometry().centre.x));
            expect (zero->barPath (0).getBounds().isEmpty() || std::isfinite (zero->barPath (0).getBounds().getWidth()), "no NaN geometry");
            zero->hoverAt (rcAt (zero->geometry().centre, 70.0, 10.0));
            expect (! zero->hoverTarget().valid());

            const auto missing = rcBuild<RadialChart> (rcProps (juce::Array<juce::var> { rcSlice ("A", 2), rcSlice ("B", juce::var()) }, juce::Array<juce::var>()), 600);
            expectEquals (missing->legendValue (1), juce::String ("No data"));
            expectEquals (missing->legendValue (0), juce::String ("100.0%"));
            expect (missing->barPath (1).isEmpty() || missing->barPath (1).getBounds().isEmpty(), "a value without data has no bar");
            expect (! ccPaint (*missing).isNull());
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

            // pixels: a marked bar carries a pattern over its colour, away from its edge (three full sweeps)
            int marked = -1;

            for (int i = 0; i < 3; ++i)
                if (! chart->markIsPlain (i))
                    marked = i;

            if (marked >= 0)
            {
                const auto img = ccPaint (*chart);
                const auto bar = chart->barPath (marked);
                const auto bounds = bar.getBounds();
                int patterned = 0;

                for (int y = (int) bounds.getY(); y < (int) bounds.getBottom(); ++y)
                    for (int x = (int) bounds.getX(); x < (int) bounds.getRight(); ++x)
                        if (bar.contains ((float) x - 3.0f, (float) y) && bar.contains ((float) x + 3.0f, (float) y)
                            && bar.contains ((float) x, (float) y - 3.0f) && bar.contains ((float) x, (float) y + 3.0f)
                            && rcDistance (img.getPixelAt (x, y), chart->seriesColour (marked)) > 40.0)
                            ++patterned;

                expect (patterned > 5, "the bar carries a pattern over its colour");
            }

            chart->setLookAndFeel (nullptr);
        }

        beginTest ("radial: the hovered bar is its colour times 1.08 (polarUtils.ts:18-29)");
        {
            const auto chart = rcBuild<RadialChart> (rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 3, 3, 3 })), 600);
            const auto g = chart->geometry();
            const auto p = rcAt (g.centre, g.minRadius + g.thickness * 0.5 + 1.0, 90.0);
            const auto base = chart->seriesColour (0);
            const auto scale = [] (juce::uint8 v) { return (juce::uint8) std::min (255, (int) std::lround (v * 1.08)); };
            const auto want = juce::Colour (scale (base.getRed()), scale (base.getGreen()), scale (base.getBlue()));
            expect (rcDistance (want, base) > 12.0);
            chart->hoverAt (p);
            expectEquals (chart->hoverTarget().index, 0);
            expect (rcDistance (ccPaint (*chart).getPixelAt ((int) p.x, (int) p.y), want) <= 6.0);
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
        // segmentedBar.css:1 (one minified line), rule by rule: `.openui-segmented-bar` height 20px, padding var(--openui-space-2xs) = 4px,
        // gap var(--openui-space-3xs) = 2px; `.openui-segmented-bar-segment` min-width 2px, height 100% of the 12 px inside the padding.
        // A flex row whose children total 100% of the content plus the gaps shrinks each in proportion to its basis, so a segment is
        // its share of (content width - (n - 1) * 2).
        beginTest ("singleBar: a 20 px track, 4 px padding, 2 px gaps, segments 12 px tall sharing the width left over (segmentedBar.css:1)");
        {
            const auto wide = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 1, 1, 2 })), 600);
            const auto track = wide->trackBounds();
            expectWithinAbsoluteError (track.getWidth(), 600.0f, 0.01f);
            expectWithinAbsoluteError (track.getHeight(), 20.0f, 0.01f);
            // content 600 - 8 = 592, less 2 gaps of 2 = 588 to share 1 : 1 : 2, so 147, 147, 294
            expectWithinAbsoluteError (wide->segmentBounds (0).getX(), 4.0f, 0.01f);
            expectWithinAbsoluteError (wide->segmentBounds (0).getWidth(), 147.0f, 0.01f);
            expectWithinAbsoluteError (wide->segmentBounds (0).getHeight(), 12.0f, 0.01f, "20 - 2 * 4");
            expectWithinAbsoluteError (wide->segmentBounds (0).getY(), track.getY() + 4.0f, 0.01f);
            expectWithinAbsoluteError (wide->segmentBounds (1).getX(), 4.0f + 147.0f + 2.0f, 0.01f);
            expectWithinAbsoluteError (wide->segmentBounds (2).getX(), 4.0f + 147.0f + 2.0f + 147.0f + 2.0f, 0.01f);
            expectWithinAbsoluteError (wide->segmentBounds (2).getWidth(), 294.0f, 0.01f);
            expectWithinAbsoluteError (wide->segmentBounds (2).getRight(), 596.0f, 0.01f, "the last segment ends at the padding");

            const auto narrow = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 1, 1, 2 })), 320);
            expectWithinAbsoluteError (narrow->segmentBounds (0).getWidth(), 77.0f, 0.01f, "(320 - 8 - 4) / 4");
            expectWithinAbsoluteError (narrow->segmentBounds (2).getWidth(), 154.0f, 0.01f);
            expectEquals (narrow->legendValue (2), juce::String ("50.0%"));
        }

        beginTest ("singleBar: a negative value is 0, a segment is at least 2 px wide, a value that is not a number draws no segment and says No data");
        {
            const auto chart = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 1, -3, 1 })), 600);
            expectWithinAbsoluteError (chart->segmentBounds (0).getWidth(), 293.0f, 0.01f, "the -3 counts as 0 in the total of 2: bases 296, 0, 296; the 0 is frozen at 2, so 592 - 2 - 4 = 586 is shared: 293 each");
            expectWithinAbsoluteError (chart->segmentBounds (1).getWidth(), 2.0f, 0.01f, "min-width 2px");

            const auto zero = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B" }), rcNumbers ({ 0, 0 })), 600);
            expectWithinAbsoluteError (zero->segmentBounds (0).getWidth(), 2.0f, 0.01f);
            expectWithinAbsoluteError (zero->segmentBounds (1).getX(), 4.0f + 2.0f + 2.0f, 0.01f, "no NaN: the second sits after the first and a gap");
            expect (std::isfinite (zero->segmentBounds (1).getX()) && std::isfinite (zero->segmentBounds (1).getWidth()));
            expectEquals (zero->legendValue (0), juce::String ("0.0%"));
            expect (! ccPaint (*zero).isNull());

            const auto missing = rcBuild<SingleStackedBarChart> (rcProps (juce::Array<juce::var> { rcSlice ("A", 1), rcSlice ("B", juce::var()), rcSlice ("C", 3) }, juce::Array<juce::var>()), 600);
            expect (missing->segmentBounds (1).isEmpty(), "no segment");
            expectEquals (missing->legendValue (1), juce::String ("No data"));
            expectWithinAbsoluteError (missing->segmentBounds (2).getWidth(), 442.5f, 0.01f, "3 of the 4 that have data, of 592 - 2");
            expectWithinAbsoluteError (missing->segmentBounds (2).getX(), 4.0f + 147.5f + 2.0f, 0.01f, "one gap: the missing segment is not rendered");
            expect (missing->slices()[1].label == "B", "written order, not sorted");
            expect (! ccPaint (*missing).isNull());
        }

        beginTest ("singleBar: paints the stylesheet: a ground track with a rounded corner, the gap and padding are the track, a 1 px line on each segment (segmentedBar.css:1)");
        {
            const auto chart = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 1, 1, 2 })), 600);
            const auto& k = theme::themeOf (*chart);
            expect (rcDistance (k.ground, k.panel) > 12.0, "the test needs a ground that differs from the panel");
            const auto img = ccPaint (*chart);
            const auto s0 = chart->segmentBounds (0), s1 = chart->segmentBounds (1);
            const auto at = [&] (float x, float y) { return img.getPixelAt ((int) x, (int) y); };

            expect (rcDistance (at (2.0f, s0.getCentreY()), k.ground) <= 6.0, "the 4 px padding is the track (--openui-background)");
            logMessage ("single bar gap distance from the ground (light): " + juce::String (rcDistance (at (s0.getRight() + 1.0f, s0.getCentreY()), k.ground)));
            expect (rcDistance (at (s0.getRight() + 1.0f, s0.getCentreY()), k.ground) <= 12.0, "so is the 2 px gap, less the faint shadow each segment casts into it (segmentedBar.css .openui-segmented-bar-segment, --openui-shadow-s)");
            expect (rcDistance (at (s0.getCentreX(), 1.0f), k.ground) <= 6.0, "and the strip above the segments");
            expect (rcDistance (at (0.0f, 0.0f), k.ground) > 6.0, "the track's own corner is rounded off (radius-s)");
            expect (rcDistance (at (s0.getX() + 0.5f, s0.getY() + 0.5f), chart->seriesColour (0)) > 12.0, "the first segment's outer corner is rounded (radius-xs)");
            expect (rcDistance (at (s0.getRight() - 0.5f, s0.getY() + 0.5f), chart->seriesColour (0)) <= 12.0, "its inner corner is square");
            const auto line = chart->seriesColour (1).overlaidWith (k.link.withAlpha (0.3f));   // --openui-border-accent-emphasis: accent blue at 0.3 in the light theme
            expect (rcDistance (line, chart->seriesColour (1)) > 12.0, "the test needs the line to show against the segment");
            expect (rcDistance (at (s1.getCentreX(), s1.getCentreY()), line) <= 6.0, "the 1 px line across a segment's middle is the link blue at 30 percent (--openui-border-accent-emphasis)");
            expect (rcDistance (at (s1.getCentreX(), s1.getCentreY() - 3.0f), chart->seriesColour (1)) <= 12.0, "and the colour just above it");
            expect (rcDistance (at (s1.getX() + 2.0f, s1.getCentreY()), chart->seriesColour (1)) <= 12.0, "the line starts 5 px in from the segment's edge");
            expect (rcDistance (at (s1.getX() + 6.0f, s1.getCentreY()), line) <= 6.0);
        }

        // --openui-border-accent-emphasis is oklch(0.546 0.215 262.881) at / 0.3 in the light tokens and / 0.4 in the dark ones (dist/styles/index.css).
        beginTest ("singleBar: in the dark theme the line is the link blue at 40 percent");
        {
            theme::OpenUILookAndFeel dark (theme::Theme::dark);
            const auto chart = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 1, 1, 2 })), 600);
            chart->setLookAndFeel (&dark);
            const auto& k = theme::themeOf (*chart);
            const auto s1 = chart->segmentBounds (1);
            const auto line = chart->seriesColour (1).overlaidWith (k.link.withAlpha (0.4f));
            expect (rcDistance (line, chart->seriesColour (1)) > 12.0);
            expect (rcDistance (ccPaint (*chart).getPixelAt ((int) s1.getCentreX(), (int) s1.getCentreY()), line) <= 6.0);
            chart->setLookAndFeel (nullptr);
        }

        // CSS flex: a segment's inline `width: p%` is its basis, flex-shrink 1 shrinks every item by free space * basis / total basis, and an item
        // that would go under min-width 2px is frozen at 2px and the free space is shared again among the rest (css-flexbox-1 9.7). Container content 592.
        beginTest ("singleBar: a segment held at min-width 2 px makes the others absorb its pixels (the CSS flex freeze loop)");
        {
            // bases 0.001 * 592 = 0.592 and 0.999 * 592 = 591.408; free = 592 - 592 - 2 = -2. The first would shrink under 2 so it is frozen at 2;
            // free is now 592 - (2 + 591.408) - 2 = -3.408, all of it taken by the second: 591.408 - 3.408 = 588 = 592 - 2 - 2. Without the freeze
            // it would be 0.999 * (592 - 2) = 589.41.
            const auto chart = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B" }), rcNumbers ({ 1, 999 })), 600);
            expectWithinAbsoluteError (chart->segmentBounds (0).getWidth(), 2.0f, 0.01f);
            expectWithinAbsoluteError (chart->segmentBounds (1).getWidth(), 588.0f, 0.01f, "592 - 2 - 2, not 589.41");
            expectWithinAbsoluteError (chart->segmentBounds (1).getX(), 8.0f, 0.01f);
            expectWithinAbsoluteError (chart->segmentBounds (1).getRight(), 596.0f, 0.01f);

            // two small ones frozen, then a large and a mid one share the rest in proportion to their bases:
            // values 1, 1, 600, 398 over 1000: bases 0.592, 0.592, 355.2, 235.616; free = 592 - 592 - 6 = -6; the two small ones are frozen at 2;
            // free = 592 - (2 + 2 + 355.2 + 235.616) - 6 = -8.816 shared over 590.816 of basis: 355.2 - 8.816 * 355.2 / 590.816 = 349.9, 235.616 - 2.9
            const auto four = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B", "C", "D" }), rcNumbers ({ 1, 1, 600, 398 })), 600);
            expectWithinAbsoluteError (four->segmentBounds (0).getWidth(), 2.0f, 0.01f);
            expectWithinAbsoluteError (four->segmentBounds (1).getWidth(), 2.0f, 0.01f);
            expectWithinAbsoluteError (four->segmentBounds (2).getWidth(), 355.2f - 8.816f * 355.2f / 590.816f, 0.01f);
            expectWithinAbsoluteError (four->segmentBounds (3).getWidth(), 235.616f - 8.816f * 235.616f / 590.816f, 0.01f);
            expectWithinAbsoluteError (four->segmentBounds (3).getRight(), 596.0f, 0.01f, "the row fills the content box exactly");
        }

        beginTest ("singleBar: one large value and fifty zeros fit the track: the large one shrinks (overflow: hidden never has to cut anything)");
        {
            juce::Array<juce::var> labels, values;
            labels.add ("Big");
            values.add (1000);

            for (int i = 0; i < 50; ++i)
            {
                labels.add ("z" + juce::String (i));
                values.add (0);
            }

            const auto chart = rcBuild<SingleStackedBarChart> (rcProps (labels, values), 600);
            // 51 segments, 50 gaps of 2 = 100 and fifty 2 px segments = 100, so the big one is 592 - 200 = 392
            expectWithinAbsoluteError (chart->segmentBounds (0).getWidth(), 392.0f, 0.01f);
            expectWithinAbsoluteError (chart->segmentBounds (50).getRight(), 596.0f, 0.01f, "the last one ends at the padding, not 100 px past the track");
            expectWithinAbsoluteError (chart->segmentBounds (50).getWidth(), 2.0f, 0.01f);
        }

        // .openui-segmented-bar { overflow: hidden }: when the 2 px minimums alone do not fit, the row is cut at the track, not painted past it.
        // chart->paint (g) is called straight into an image wider than the track: paintEntireComponent would clip to the component's own bounds,
        // which hides a missing clip (the tests that came with task 1.5 probed outside the component and so could not fail). Mutation run: with
        // the reduceClipRegion (shape) in paintPlot removed, the probe past the track's right edge reads a segment colour and this fails.
        beginTest ("singleBar: segments that cannot fit are clipped to the track (overflow: hidden)");
        {
            juce::Array<juce::var> labels, values;

            for (int i = 0; i < 300; ++i)
            {
                labels.add ("s" + juce::String (i));
                values.add (i == 0 ? 1000 : 0);   // one large value and the rest zero: 299 minimums of 2 px and their gaps are 1196 px, the track 600
            }

            const auto chart = rcBuild<SingleStackedBarChart> (rcProps (labels, values), 600);
            const auto& k = theme::themeOf (*chart);
            const auto track = chart->trackBounds();
            expect (chart->segmentBounds (299).getRight() > track.getRight() + 50.0f, "the layout really overflows the track: " + juce::String (chart->segmentBounds (299).getRight()));
            juce::Image img (juce::Image::ARGB, 1400, chart->getHeight(), true);
            {
                juce::Graphics g (img);
                g.fillAll (k.panel);
                chart->paint (g);
            }
            const auto y = (int) chart->segmentBounds (0).getCentreY();

            for (const int x : { 604, 700, 900 })
                expect (rcDistance (img.getPixelAt (x, y), k.panel) <= 2.0, "nothing is painted past the track's right edge, at x " + juce::String (x));

            expect (rcDistance (img.getPixelAt (300, y), k.panel) > 6.0, "while the track itself is painted");
        }

        beginTest ("singleBar: the separator sits between the bar and the default legend, 12 px each side (SegmentedBar.tsx:228-240, --gap space-m)");
        {
            const auto chart = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B" }), rcNumbers ({ 1, 1 })), 600);
            const auto& k = theme::themeOf (*chart);
            const auto img = ccPaint (*chart);
            expect (rcDistance (img.getPixelAt (300, 32), k.hairline) <= 6.0, "a 1 px line at 20 + 12");
            expect (chart->legendEntryBounds (0).getY() >= 45, "the legend starts at 20 + 12 + 1 + 12");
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

            // the tooltip is anchored at the segment's top centre, not at the pointer (SegmentedBar.tsx:35-45, placement "top")
            chart->hoverAt ({ r.getX() + 3.0f, r.getCentreY() });
            expectEquals (chart->hoverTarget().index, 2);
            expectWithinAbsoluteError ((float) chart->tooltipBounds().getCentreX(), r.getCentreX(), 1.0f, "centred on the segment, not at the pointer");
            chart->hoverAt (r.getCentre());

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
            const auto p = chart->segmentBounds (0).getCentre() - juce::Point<float> (0.0f, 3.0f);   // clear of the 1 px line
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

            int marked = chart->markIsPlain (0) ? 1 : 0;
            const auto img = ccPaint (*chart);
            const auto box = chart->segmentBounds (marked);
            int patterned = 0;

            for (int y = (int) box.getY() + 2; y < (int) box.getBottom() - 2; ++y)
                for (int x = (int) box.getX() + 2; x < (int) box.getRight() - 2; ++x)
                    if (std::abs ((float) y - box.getCentreY()) > 2.0f   // clear of the 1 px line
                        && rcDistance (img.getPixelAt (x, y), chart->seriesColour (marked)) > 40.0)
                        ++patterned;

            expect (patterned > 5, "the segment carries a pattern over its colour");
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
            expectWithinAbsoluteError (chart->segmentBounds (1).getWidth(), 0.75f * 590.0f, 0.01f, "3 of 4 of (592 - one gap of 2)");

            const auto runsBefore = chart->layoutRuns();
            panel.beginPatch();
            panel.pushPatch ("nums = [3, 3]\n");
            panel.endPatch();
            panel.flushForTesting();
            expect (dynamic_cast<SingleStackedBarChart*> (panel.reconciler().find ("root")) == chart);
            expectWithinAbsoluteError (chart->segmentBounds (1).getWidth(), 295.0f, 0.01f, "the edit is read in place: half of 590");
            chart->segmentBounds (0);
            expect (chart->layoutRuns() > runsBefore, "the edited data found a new layout, not the old one");
            expectEquals ((int) panel.diagnostics().size(), 0);
        }
        // Task 1.5 review: the flex freeze loop ran again on every paint, hit test and tooltip. It runs once per layout now: the data, the size and
        // the theme each start a new one, and nothing else does. Mutation run: with the cache bypassed this fails on the first count.
        beginTest ("singleBar: the segment layout is found once and reused by paint, hit testing, the tooltip and the legend; size and theme each redo it");
        {
            theme::OpenUILookAndFeel dark (theme::Theme::dark);
            const auto chart = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B", "C", "D" }), rcNumbers ({ 5, 3, 0, 9 })), 600);
            chart->segmentBounds (0);
            const auto base = chart->layoutRuns();
            expect (base >= 1, "the first look found a layout");

            for (int i = 0; i < 5; ++i)
            {
                ccPaint (*chart);
                chart->hoverAt (chart->segmentBounds (1).getCentre());
                chart->tooltipText();
                chart->segmentLineBounds (3);
            }

            expectEquals (chart->layoutRuns(), base, "five rounds of paint, hover and tooltip reused the layout");

            chart->setSize (500, chart->getHeight());
            chart->segmentBounds (0);
            chart->segmentBounds (1);
            expectEquals (chart->layoutRuns(), base + 1, "a new width found one new layout");

            chart->setLookAndFeel (&dark);
            chart->segmentBounds (0);
            chart->segmentBounds (2);
            expectEquals (chart->layoutRuns(), base + 2, "a theme change found one new layout");
            chart->setLookAndFeel (nullptr);

            chart->segmentBounds (0);
            expectEquals (chart->layoutRuns(), base + 3, "and switching back one more");
        }

        // Task 1.5 review: the 1 px line across each segment is the link blue at 30 percent (light and high contrast). In high contrast a segment
        // is told apart by its mark, so the line is a finish on top of it: it must still be drawn, in the span the stylesheet gives it, and
        // must not spill into the gap or the padding beside the segment.
        beginTest ("singleBar high contrast: the segment line is the link colour at 30 percent over a plain segment, 5 px in from each side, and nowhere else");
        {
            theme::OpenUILookAndFeel contrast (theme::Theme::highContrast);
            const auto chart = rcBuild<SingleStackedBarChart> (rcProps (rcStrings ({ "A", "B", "C" }), rcNumbers ({ 1, 1, 1 })), 600);
            chart->setLookAndFeel (&contrast);
            const auto& k = theme::themeOf (*chart);
            const auto img = ccPaint (*chart);
            int checked = 0;

            for (int e = 0; e < 3; ++e)
            {
                const auto line = chart->segmentLineBounds (e);
                const auto box = chart->segmentBounds (e);
                expect (! line.isEmpty(), "segment " + juce::String (e) + " has a line");
                expect (line.getX() >= box.getX() + SingleStackedBarChart::lineInset - 0.01f && line.getRight() <= box.getRight() - SingleStackedBarChart::lineInset + 0.01f,
                        "the line is inset 5 px on each side of its segment");

                if (! chart->markIsPlain (e))
                    continue;   // a marked segment carries a pattern over its fill, so only a plain one has a known colour under the line

                ++checked;
                const auto expected = chart->seriesColour (e).interpolatedWith (k.link, SingleStackedBarChart::lineAlphaLight);
                const auto y = (int) line.getY();
                const auto onLine = img.getPixelAt ((int) line.getCentreX(), y);
                const auto beside = img.getPixelAt ((int) line.getCentreX(), y - 3);
                expect (rcDistance (onLine, expected) <= 8.0, "the line is the series colour with the link colour at 30 percent, distance " + juce::String (rcDistance (onLine, expected)));
                expect (rcDistance (onLine, beside) > 6.0, "and it differs from the segment around it, distance " + juce::String (rcDistance (onLine, beside)));
                expect (rcDistance (img.getPixelAt ((int) (box.getX() + 2.0f), y), chart->seriesColour (e)) <= 8.0, "inside the 5 px inset the segment is its plain colour");
            }

            expect (checked >= 1, "the theme has at least one plain segment to probe");
            chart->setLookAndFeel (nullptr);
        }

    }
};

static RoundRadialBarTests roundRadialBarTests;
