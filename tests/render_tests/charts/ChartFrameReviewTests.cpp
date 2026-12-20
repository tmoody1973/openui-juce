#include "ChartTestSupport.h"

// Milestone 5, task 1.2 review round 1 (MOO-949): the series mark in the stacked legend and the tooltip, the full text of a
// cut x label on hover (CondensedXAxis.tsx), the label kept at its category centre, and a theme switch that wraps the row
// legend telling the parent. Its own group, "Chart frame review"; ChartCoreTests keeps "Chart core".
// Everything paints into a juce::Image; no test opens a window.
class ChartFrameReviewTests final : public juce::UnitTest
{
public:
    ChartFrameReviewTests() : juce::UnitTest ("Chart frame review", "render") {}

    void runTest() override  { fixRoundOneTests(); }

private:
    void fixRoundOneTests()
    {
        beginTest ("stackedLegendShowsSeriesMarks");
        for (auto which : { theme::Theme::highContrast, theme::Theme::light })
        {
            theme::OpenUILookAndFeel look (which);
            CoreTestChart c (CoreTestChart::Kind::bar, ChartFrame::LegendStyle::stacked);
            c.setLookAndFeel (&look);
            c.setData (ccData (2));
            c.setBounds (0, 0, 500, c.getPreferredHeight (500));
            const auto img = ccPaint (c);
            const auto ground = theme::tokensFor (which).panel;
            const auto strip = [&] (int i) { const auto r = c.legendEntryBounds (i); return juce::Rectangle<int> (r.getX() + 8, r.getY() + 4, 16, r.getHeight() - 8); };
            const auto m0 = ccMask (img, strip (0), ground), m1 = ccMask (img, strip (1), ground);
            expect (std::count (m0.begin(), m0.end(), true) > 20, "a swatch is drawn");
            if (which == theme::Theme::highContrast)
                expect (ccDiffer (m0, m1) > 6, "high contrast: two rows, two marks");
            else
                expect (ccDiffer (m0, m1) <= 2, "light: the same square");
            c.setLookAndFeel (nullptr);
        }

        beginTest ("tooltipSwatchShowsSeriesMark");
        for (auto which : { theme::Theme::highContrast, theme::Theme::light })
        {
            theme::OpenUILookAndFeel look (which);
            CoreTestChart c;
            c.setLookAndFeel (&look);
            c.setData (ccData (2));
            c.setBounds (0, 0, 400, c.getPreferredHeight (400));
            c.hoverAt (c.plotBounds().getCentre());
            const auto img = ccPaint (c);
            const auto box = c.tooltipBounds();
            // two items: title, then each row is name over value (2 x 15 px), 4 px apart, inside 6 px padding
            const auto strip = [&] (int k) { return juce::Rectangle<int> (box.getX() + 6, box.getY() + 6 + 15 + 4 + k * 34, 16, 15); };
            const auto field = theme::tokensFor (which).field;
            const auto m0 = ccMask (img, strip (0), field), m1 = ccMask (img, strip (1), field);
            expect (std::count (m0.begin(), m0.end(), true) > 20, "a swatch is drawn");
            if (which == theme::Theme::highContrast)
                expect (ccDiffer (m0, m1) > 6, "high contrast: two rows, two marks");
            else
                expect (ccDiffer (m0, m1) <= 2, "light: the same square");
            c.setLookAndFeel (nullptr);
        }

        beginTest ("truncatedLabelShowsFullTextOnHover");
        {
            const auto full = juce::String::repeatedString ("Quarterly revenue ", 4).trimEnd();
            ChartData d;
            d.categories = { full, "B" };
            d.series = { "S" };
            d.values = { { 1.0, 2.0 } };
            CoreTestChart c;
            c.setData (d);
            c.setBounds (0, 0, 400, c.getPreferredHeight (400));
            const auto plot = c.plotBounds();

            c.hoverAt ({ c.categoryCentre (0, plot), plot.getBottom() + 10.0f });
            expect (! c.hoverTarget().valid(), "not a data hover");
            expect (c.tooltipText() == std::vector<juce::String> { full }, "the full label");
            const auto t = c.tooltipBounds();
            expect (! t.isEmpty() && c.getLocalBounds().contains (t), "inside the chart");
            expect (t.getWidth() <= 240 && t.getHeight() > 30, "wrapped inside the tooltip's width");
            ccPaint (c);

            c.hoverAt ({ c.categoryCentre (1, plot), plot.getBottom() + 10.0f });
            expect (c.tooltipText().empty() && c.tooltipBounds().isEmpty(), "a label that fits has no tooltip");

            c.hoverAt (plot.getCentre());
            expect (c.hoverTarget().valid() && c.tooltipText().size() == 2, "back to the data tooltip");
        }

        beginTest ("edgeLabelsUseTheMarginNotTheEllipsis");
        {
            // A dense, narrow chart (request 7's loudness over time): labels are thinned, each label's box is wider than
            // one slot, so the first box reaches past the plot's left edge into the y-axis margin. Clipping that box to the
            // plot cut "0:00" to "0…"; the chart area has room for it.
            ChartData d;
            for (int i = 0; i < 40; ++i)
                d.categories.push_back ("0:" + juce::String (i).paddedLeft ('0', 2));
            d.series = { "S" };
            d.values = { std::vector<std::optional<double>> (40, 1.0) };
            CoreTestChart c;
            c.setData (d);
            c.setBounds (0, 0, 300, c.getPreferredHeight (300));
            const auto plot = c.plotBounds();

            c.hoverAt ({ c.categoryCentre (0, plot), plot.getBottom() + 10.0f });
            expect (c.tooltipText().empty(), "the first label is drawn whole: "
                                                 + (c.tooltipText().empty() ? juce::String() : c.tooltipText().front()));
        }

        beginTest ("xLabelStaysAtCategoryCentre");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light);
            ChartData d;
            for (int i = 0; i < 12; ++i)
                d.categories.push_back (i == 0 ? juce::String ("x") : juce::String ("Long category"));
            d.series = { "S" };
            d.values = { std::vector<std::optional<double>> (12, 1.0) };
            CoreTestChart c;
            c.setLookAndFeel (&light);
            c.setData (d);
            c.setBounds (0, 0, 400, c.getPreferredHeight (400));
            const auto plot = c.plotBounds();
            const auto img = ccPaint (c);
            const auto panel = theme::tokensFor (theme::Theme::light).panel;
            int lo = 100000, hi = -1;
            for (int x = (int) plot.getX(); x < (int) plot.getX() + (int) c.slotWidth (plot); ++x)
                for (int y = (int) plot.getBottom() + 3; y < (int) plot.getBottom() + 21; ++y)
                    if (! ccNear (img.getPixelAt (x, y), panel, 40))
                    {
                        lo = std::min (lo, x);
                        hi = std::max (hi, x);
                    }
            expect (hi >= lo, "the first label is drawn");
            const auto centre = 0.5f * (float) (lo + hi + 1);
            expectWithinAbsoluteError (centre, c.categoryCentre (0, plot), 2.0f, "a short label sits on its category");
            c.setLookAndFeel (nullptr);
        }

        beginTest ("themeSwitchRelayoutsWrappedLegend");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light), contrast (theme::Theme::highContrast);
            CoreTestChart c;
            c.setLookAndFeel (&light);
            c.setData (ccData (4));
            c.setBounds (0, 0, 1000, c.getPreferredHeight (1000));
            const auto fit = c.legendEntryBounds (3).getRight() + 1;
            const auto lightHeight = c.getPreferredHeight (fit);
            c.setSize (fit, lightHeight);
            expectEquals (c.legendEntryBounds (3).getY(), c.legendEntryBounds (0).getY(), "one legend row in light");

            int told = 0;
            c.onPreferredSizeChanged = [&] { ++told; c.setSize (c.getWidth(), c.getPreferredHeight (c.getWidth())); };
            c.setLookAndFeel (&contrast);
            expect (told > 0, "the parent is told");
            expect (c.legendEntryBounds (3).getY() > c.legendEntryBounds (0).getY(), "the wider swatches wrap the legend");
            expect (c.getHeight() > lightHeight && c.getLocalBounds().contains (c.legendEntryBounds (3)), "nothing clipped");

            c.onPreferredSizeChanged = nullptr;
            c.setLookAndFeel (nullptr);
        }
    }
};

static ChartFrameReviewTests chartFrameReviewTests;
