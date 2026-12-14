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
};

static RoundRadialBarTests roundRadialBarTests;
