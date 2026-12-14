#include <cmath>
#include <limits>
#include <openui_juce/openui_juce.h>
#include <openui_juce/components/charts/ChartCore.h>
#include <openui_juce/components/charts/ChartFrame.h>

using namespace openui;
using namespace openui::render;
using namespace openui::render::charts;

// Milestone 5, Track 1, task 1.2 (MOO-949): the chart core's pure functions against the reference values
// (docs/plans/research/m5-reference-behaviour.md sections 0.1 to 0.5 and 1.1) and ChartFrame's shared behaviour through a
// small test subclass. Everything paints into a juce::Image; no test opens a window.

namespace
{
    juce::var ccList (std::initializer_list<juce::var> items)
    {
        juce::Array<juce::var> a;
        for (auto& v : items)
            a.add (v);
        return a;
    }

    juce::var ccSeries (const juce::String& name, juce::var values)
    {
        auto* c = new lang::ComponentValue ("Series", name);
        c->setProperty ("category", name);
        c->setProperty ("values", values);
        return juce::var (c);
    }

    juce::var ccProps (juce::var labels, juce::var series)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("labels", labels);
        o->setProperty ("series", series);
        return juce::var (o);
    }

    bool ccIs (std::optional<double> v, double want)  { return v.has_value() && std::abs (*v - want) < 1e-12; }

    bool ccNear (juce::Colour a, juce::Colour b, int tol)
    {
        return std::abs (a.getRed() - b.getRed()) <= tol && std::abs (a.getGreen() - b.getGreen()) <= tol
               && std::abs (a.getBlue() - b.getBlue()) <= tol;
    }

    /** A cartesian chart for the tests: `line` strokes each series through its points, `bar` fills a rect per value. It
        keeps a path and a gradient built from the theme, as a real chart would, to prove lookAndFeelChanged drops them. */
    class CoreTestChart final : public ChartFrame
    {
    public:
        enum class Kind { line, bar };

        explicit CoreTestChart (Kind k = Kind::line, LegendStyle style = LegendStyle::row) : kind (k)
        {
            legendStyle = style;
            compactInCompositeBody = true;
        }

        void update (const ComponentProps& p, const RenderContext& ctx) override  { applyCartesianProps (p, ctx); }

        int drops = 0;
        bool cached = false;
        juce::Colour cachedColour;

        using ChartFrame::categoryCentre;
        using ChartFrame::slotWidth;

    protected:
        void paintPlot (juce::Graphics& g, juce::Rectangle<float> plot) override
        {
            if (! cached)
            {
                cachedPath.clear();
                cachedPath.addRectangle (plot);
                cachedGradient = juce::ColourGradient (seriesColour (0), plot.getTopLeft(), seriesColour (0).withAlpha (0.0f),
                                                       plot.getBottomLeft(), false);
                cachedColour = cachedGradient.getColourAtPosition (0.0);
                cached = true;
            }

            const auto scale = yScale (plot);
            const auto& d = chartData();
            const auto slot = slotWidth (plot);

            for (int s = 0; s < d.seriesCount(); ++s)
            {
                if (isHidden (s))
                    continue;

                juce::Path line;
                bool started = false;

                for (int r = 0; r < d.rows(); ++r)
                {
                    const auto v = d.values[(size_t) s][(size_t) r];
                    if (! v)
                        continue;

                    const auto x = categoryCentre (r, plot);
                    const auto y = (float) scale (*v);

                    if (kind == Kind::bar)
                    {
                        juce::Path bar;
                        const auto w = slot * 0.4f, x0 = x - slot * 0.45f + (float) s * slot * 0.45f;
                        bar.addRectangle (juce::Rectangle<float>::leftTopRightBottom (x0, y, x0 + w, (float) scale (0.0)));
                        fillSeries (g, bar, s);
                        continue;
                    }

                    if (! started)
                        line.startNewSubPath (x, y);
                    else
                        line.lineTo (x, y);
                    started = true;
                }

                if (kind == Kind::line)
                {
                    strokeSeries (g, line, s, 2.0f);

                    if (! markIsPlain (s))
                        for (int r = 0; r < d.rows(); ++r)
                            if (const auto v = d.values[(size_t) s][(size_t) r])
                                drawMarker (g, { categoryCentre (r, plot), (float) scale (*v) }, s, 4.0f);
                }
            }
        }

        HoverTarget targetAt (juce::Point<float> p, juce::Rectangle<float> plot) const override
        {
            if (! plot.contains (p) || chartData().rows() == 0)
                return {};

            return { juce::jlimit (0, chartData().rows() - 1, (int) ((p.x - plot.getX()) / slotWidth (plot))), -1 };
        }

        std::vector<TooltipItem> tooltipItems (HoverTarget t) const override
        {
            std::vector<TooltipItem> items;
            const auto& d = chartData();

            for (int s = 0; s < d.seriesCount(); ++s)
                if (! isHidden (s))
                    items.push_back ({ d.series[(size_t) s], tooltipValueText (d.values[(size_t) s][(size_t) t.index]), s });

            return items;
        }

        void dropThemeCaches() override
        {
            ++drops;
            cached = false;
            cachedPath.clear();
        }

    private:
        Kind kind;
        juce::Path cachedPath;
        juce::ColourGradient cachedGradient;
    };

    /** Paints `c` onto an image filled with the theme's panel, as it sits in a Panel. */
    juce::Image ccPaint (juce::Component& c)
    {
        juce::Image img (juce::Image::ARGB, c.getWidth(), c.getHeight(), true);
        juce::Graphics g (img);
        g.fillAll (theme::themeOf (c).panel);
        c.paintEntireComponent (g, false);
        return img;
    }

    ChartData ccData (int seriesCount, int rows = 3)
    {
        ChartData d;
        for (int r = 0; r < rows; ++r)
            d.categories.push_back ("C" + juce::String (r));
        for (int s = 0; s < seriesCount; ++s)
        {
            d.series.push_back ("Series " + juce::String (s));
            d.values.push_back ({});
            for (int r = 0; r < rows; ++r)
                d.values.back().push_back (10.0 * (s + 1) + r);
        }
        return d;
    }

    /** Which pixels of `area` are not the ground colour: a colour-free picture of a mark. */
    std::vector<bool> ccMask (const juce::Image& img, juce::Rectangle<int> area, juce::Colour ground)
    {
        std::vector<bool> m;
        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
                m.push_back (! ccNear (img.getPixelAt (x, y), ground, 40));
        return m;
    }

    int ccDiffer (const std::vector<bool>& a, const std::vector<bool>& b)
    {
        int n = 0;
        for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
            n += a[i] != b[i] ? 1 : 0;
        return n + (int) std::max (a.size(), b.size()) - (int) std::min (a.size(), b.size());
    }
}

class ChartCoreTests final : public juce::UnitTest
{
public:
    ChartCoreTests() : juce::UnitTest ("Chart core", "render") {}

    void runTest() override
    {
        pureFunctions();
        legendTests();
        tooltipTests();
        dataStateTests();
        themeTests();
        markTests();
    }

private:
    void pureFunctions()
    {
        beginTest ("toChartNumber: finite numbers, numeric strings and booleans; null otherwise (chartValue.ts)");
        expect (ccIs (toChartNumber (5), 5.0) && ccIs (toChartNumber (-2.5), -2.5) && ccIs (toChartNumber (0), 0.0));
        expect (ccIs (toChartNumber ((juce::int64) 7), 7.0));
        expect (! toChartNumber (std::numeric_limits<double>::quiet_NaN()).has_value());
        expect (! toChartNumber (std::numeric_limits<double>::infinity()).has_value());
        expect (! toChartNumber ("").has_value() && ! toChartNumber ("   ").has_value() && ! toChartNumber ("abc").has_value());
        expect (ccIs (toChartNumber ("12"), 12.0) && ccIs (toChartNumber (" 3.5 "), 3.5) && ccIs (toChartNumber ("0x10"), 16.0));
        expect (! toChartNumber ("Infinity").has_value());
        expect (ccIs (toChartNumber (true), 1.0) && ccIs (toChartNumber (false), 0.0));
        expect (! toChartNumber (juce::var()).has_value() && ! toChartNumber (juce::var::undefined()).has_value());
        expect (! toChartNumber (ccList ({ 1 })).has_value());
        expectEquals (tooltipValueText (std::nullopt), juce::String ("No data"));

        beginTest ("asArray: null is [], a scalar is wrapped, an array is kept (helpers.ts)");
        expectEquals (asArray (juce::var()).size(), 0);
        expectEquals (asArray (juce::var (3)).size(), 1);
        expectEquals (asArray (ccList ({ 1, 2 })).size(), 2);

        beginTest ("buildChartData: one row per label, short series leave gaps, first-seen order, later duplicates overwrite");
        {
            const auto d = buildChartData (ccList ({ "A", "B", "C" }),
                                           ccList ({ ccSeries ("Empty", ccList ({})), ccSeries ("S1", ccList ({ 1, 2 })),
                                                     ccSeries ("S2", ccList ({ juce::var(), 5, "6" })), ccSeries ("S1", ccList ({ 9 })) }));
            expectEquals (d.rows(), 3);
            expect (d.series == std::vector<juce::String> { "S1", "S2" });
            expect (ccIs (d.values[0][0], 9.0) && ccIs (d.values[0][1], 2.0) && ! d.values[0][2].has_value());
            expect (! d.values[1][0].has_value() && ccIs (d.values[1][1], 5.0) && ccIs (d.values[1][2], 6.0));

            const auto one = buildChartData (juce::var ("Only"), ccList ({ ccSeries ("S", ccList ({ 1 })) }));
            expect (one.categories == std::vector<juce::String> { "Only" });

            std::vector<SeriesInput> inputs { { "X", { 1, 2 } } };
            const auto typed = buildChartData (ccList ({ "a", "b" }), inputs);
            expect (typed.series == std::vector<juce::String> { "X" } && ccIs (typed.values[0][1], 2.0));
        }

        beginTest ("buildChartData: tabular rows, column 0 the category, labels[1..] the series (helpers.ts)");
        {
            const auto d = buildChartData (ccList ({ "day", "views", "users" }),
                                           ccList ({ ccList ({ "Mon", 100, 50 }), ccList ({ "Tue", "x", juce::var() }) }));
            expect (d.categories == std::vector<juce::String> { "Mon", "Tue" });
            expect (d.series == std::vector<juce::String> { "views", "users" });
            expect (ccIs (d.values[0][0], 100.0) && ! d.values[0][1].has_value() && ccIs (d.values[1][0], 50.0) && ! d.values[1][1].has_value());
        }

        beginTest ("paletteIndices: 1 is {5}, 2 is {4,6}, 3+ centred and wrapped (paletteUtils.ts)");
        expect (paletteIndices (0).empty());
        expect (paletteIndices (1) == std::vector<int> { 5 });
        expect (paletteIndices (2) == std::vector<int> { 4, 6 });
        expect (paletteIndices (3) == std::vector<int> { 4, 5, 6 });
        expect (paletteIndices (4) == std::vector<int> { 4, 5, 6, 7 });
        expect (paletteIndices (11) == std::vector<int> { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 });
        expect (paletteIndices (12) == std::vector<int> { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0 });

        beginTest ("formatTick: K/M/B/T, one decimal below 10, toFixed(2) for fractions (styleUtils.ts)");
        const std::pair<double, const char*> ticks[] = {
            { 0, "0" }, { 5, "5" }, { 999, "999" }, { -40, "-40" }, { 1.5, "1.50" }, { -2.25, "-2.25" }, { 0.125, "0.13" },
            { 1.005, "1.00" }, { 1000, "1.0K" }, { 1250, "1.3K" }, { 1500, "1.5K" }, { 9999, "10.0K" }, { 10000, "10K" },
            { 25000, "25K" }, { -1500, "-1.5K" }, { 1e6, "1.0M" }, { 2.5e9, "2.5B" }, { 1.2e13, "12T" }, { 3e12, "3.0T" }
        };
        for (auto& [value, want] : ticks)
            expectEquals (formatTick (value), juce::String (want), "formatTick " + juce::String (value));

        beginTest ("formatTooltipValue: grouping below 100000, floor to one decimal with K/M/B/T above");
        const std::pair<double, const char*> tips[] = {
            { 0, "0" }, { 5, "5" }, { -5, "-5" }, { 1234.5678, "1,234.568" }, { 99999, "99,999" }, { 0.5, "0.5" },
            { 1.0005, "1.001" }, { 100000, "100K" }, { 123456, "123.4K" }, { 1999999, "1.9M" }, { -2500000, "-2.5M" },
            { 1e12, "1T" }, { 1.23456e15, "1234.5T" }
        };
        for (auto& [value, want] : tips)
            expectEquals (formatTooltipValue (value), juce::String (want), "formatTooltipValue " + juce::String (value));

        beginTest ("yAxisWidth: widest tick + 10, clamped to 20..200, 40 with no ticks (styleUtils.ts, useYAxisWidth.ts)");
        {
            const auto f = chartLabelFont();
            const auto w = [&] (const char* s) { return (int) std::ceil (juce::GlyphArrangement::getStringWidth (f, s)); };
            expectEquals (yAxisWidth ({}, f), 40);
            expectEquals (yAxisWidth ({ "1" }, f), std::max (20, w ("1") + 10));
            expectEquals (yAxisWidth ({ "0", "500", "1.0K" }, f), std::max (20, std::max ({ w ("0"), w ("500"), w ("1.0K") }) + 10));
            expectEquals (yAxisWidth ({ juce::String::repeatedString ("8", 80) }, f), 200);
            expectEquals (tickCountFor (296), 7);
            expectEquals (tickCountFor (50), 2);
        }

        beginTest ("planXLabels: interval, label width, ellipsis, angled variant, minimum height 30 (xAxisLabelLayout.ts)");
        {
            const auto f = chartLabelFont();
            const std::vector<juce::String> months { "Jan", "Feb", "Mar", "Apr", "May" };
            auto p = planXLabels (months, 100.0, f);
            expectEquals (p.interval, 1);
            expectWithinAbsoluteError (p.labelWidth, 92.0, 1e-9);
            expectWithinAbsoluteError (p.height, 30.0, 1e-9);
            expectWithinAbsoluteError (p.angle, 0.0, 1e-9);

            p = planXLabels (months, 10.0, f);   // a label always gets min(width, 40) + 8
            double w = 0;
            for (auto& m : months)
                w = std::max (w, (double) juce::GlyphArrangement::getStringWidth (f, m));
            const auto interval = std::min (5, std::max (1, (int) std::ceil ((std::min (w, 40.0) + 8.0) / 10.0)));
            expectEquals (p.interval, interval);
            expectWithinAbsoluteError (p.labelWidth, 10.0 * interval - 8.0, 1e-9);

            const std::vector<juce::String> longs { juce::String::repeatedString ("Quarterly revenue ", 6) };
            p = planXLabels (longs, 20.0, f);
            expectEquals (p.interval, 1);   // min(n, ...): one label never skips itself
            const auto cut = truncateToWidth (longs[0], 52.0, f);
            expect (cut.endsWith (juce::String::fromUTF8 ("\xe2\x80\xa6")), "ellipsis glyph");
            expect (juce::GlyphArrangement::getStringWidth (f, cut) <= 52.0f);
            expectEquals (truncateToWidth ("Jan", 100.0, f), juce::String ("Jan"));

            XLabelOptions angled;
            angled.angled = true;
            const std::vector<juce::String> wide { juce::String::repeatedString ("W", 8), "x" };
            const double ww = juce::GlyphArrangement::getStringWidth (f, wide[0]);
            p = planXLabels (wide, 20.0, f, angled);
            const double sin45 = std::sin (juce::MathConstants<double>::pi / 4.0);
            expectWithinAbsoluteError (p.angle, -45.0, 1e-9);
            expectEquals (p.interval, (int) std::ceil (15.0 / sin45 / 20.0));
            const double h = std::max (30.0, std::ceil ((ww + 15.0) * sin45) + 4.0);
            expectWithinAbsoluteError (p.height, h, 1e-9);
            expectWithinAbsoluteError (p.labelWidth, (h - 4.0) / sin45 - 15.0, 1e-9);

            angled.maxHeight = 40.0;   // the cap wins
            expectWithinAbsoluteError (planXLabels (wide, 20.0, f, angled).height, 40.0, 1e-9);
            expectWithinAbsoluteError (planXLabels ({}, 20.0, f).height, 30.0, 1e-9);
        }
    }

    void legendTests()
    {
        beginTest ("legendLastVisibleCannotHide");
        {
            CoreTestChart c;
            c.setBounds (0, 0, 400, 340);
            c.setData (ccData (2));
            expect (c.toggleSeries (0) && c.isHidden (0));
            expect (! c.toggleSeries (1), "the last shown series refuses to hide");
            expect (! c.isHidden (1));
            c.handleClick (c.legendEntryBounds (1).getCentre().toFloat());
            expect (! c.isHidden (1), "nor through a click");
            c.handleClick (c.legendEntryBounds (0).getCentre().toFloat());
            expect (! c.isHidden (0), "a click shows a hidden series again");
        }

        beginTest ("stackedLegendLimitsTo6Below450");
        {
            CoreTestChart c (CoreTestChart::Kind::bar, ChartFrame::LegendStyle::stacked);
            c.setData (ccData (9));
            c.setBounds (0, 0, 400, c.getPreferredHeight (400));
            expect (! c.legendEntryBounds (5).isEmpty() && c.legendEntryBounds (6).isEmpty(), "six rows shown");
            expect (! c.showMoreBounds().isEmpty(), "Show more");
            c.handleClick (c.showMoreBounds().getCentre().toFloat());
            c.setBounds (0, 0, 400, c.getPreferredHeight (400));
            expect (! c.legendEntryBounds (8).isEmpty(), "Show more shows them all");

            CoreTestChart few (CoreTestChart::Kind::bar, ChartFrame::LegendStyle::stacked);
            few.setData (ccData (5));
            few.setBounds (0, 0, 500, few.getPreferredHeight (500));
            expect (! few.legendEntryBounds (4).isEmpty() && few.showMoreBounds().isEmpty(), "five fit with no button");
            for (int i = 0; i < 5; ++i)
                expectEquals (few.legendEntryBounds (i).getHeight(), 32, "stacked rows are 32 high");
        }

        beginTest ("hiddenSeriesDrawnAtOpacity0point3InLegend");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light);
            CoreTestChart c;
            c.setLookAndFeel (&light);
            c.setData (ccData (2));
            c.setBounds (0, 0, 400, c.getPreferredHeight (400));
            expect (c.toggleSeries (1));
            const auto img = ccPaint (c);
            const auto panel = theme::themeOf (c).panel;
            const auto shown = img.getPixelAt (c.legendEntryBounds (0).getX() + 5, c.legendEntryBounds (0).getCentreY());
            const auto faded = img.getPixelAt (c.legendEntryBounds (1).getX() + 5, c.legendEntryBounds (1).getCentreY());
            expect (ccNear (shown, c.seriesColour (0), 2), "a shown swatch is its colour");
            expect (ccNear (faded, panel.interpolatedWith (c.seriesColour (1), 0.3f), 3), "a hidden swatch is at 0.3");
            c.setLookAndFeel (nullptr);
        }
    }

    void tooltipTests()
    {
        beginTest ("tooltipFlipsLeftAtRightEdge");
        {
            CoreTestChart c;
            c.setData (ccData (2));
            c.setBounds (0, 0, 400, c.getPreferredHeight (400));
            const auto plot = c.plotBounds();
            const juce::Point<float> right (plot.getRight() - 4.0f, plot.getCentreY());
            c.hoverAt (right);
            expect (c.hoverTarget().valid());
            expect ((float) c.tooltipBounds().getRight() <= right.x - 19.0f, "flipped to the left of the pointer");
            const juce::Point<float> left (plot.getX() + 4.0f, plot.getCentreY());
            c.hoverAt (left);
            expect ((float) c.tooltipBounds().getX() >= left.x + 19.0f, "right of the pointer, offset 20");
            expect (c.tooltipBounds().getWidth() >= 128 && c.tooltipBounds().getWidth() <= 240);
        }

        beginTest ("tooltipStaysInsideBounds");
        {
            CoreTestChart c;
            c.setData (ccData (12));
            for (auto size : { juce::Point<int> (400, 0), juce::Point<int> (160, 0), juce::Point<int> (100, 0) })
            {
                c.setBounds (0, 0, size.x, c.getPreferredHeight (size.x));
                const auto plot = c.plotBounds();
                for (float fx : { 0.05f, 0.5f, 0.95f })
                    for (float fy : { 0.05f, 0.5f, 0.95f })
                    {
                        c.hoverAt ({ plot.getX() + fx * plot.getWidth(), plot.getY() + fy * plot.getHeight() });
                        const auto t = c.tooltipBounds();
                        expect (! t.isEmpty() && c.getLocalBounds().contains (t), "inside at width " + juce::String (size.x));
                    }
            }
            const auto lines = c.tooltipText();
            expectEquals ((int) lines.size(), 7, "title, five rows and the footer");
            expectEquals (lines.back(), juce::String ("Click to view all 7"));
        }
    }

    void dataStateTests()
    {
        beginTest ("allNullSeriesKeepsAxesAndLegend");
        {
            CoreTestChart c;
            c.setBounds (0, 0, 400, 340);
            ComponentProps p;
            RenderContext ctx;
            juce::Array<juce::var> values;
            p.props = ccProps (ccList ({ "A", "B", "C" }), ccList ({ ccSeries ("S", values) }));
            c.update (p, ctx);
            expect (! c.showsEmptyState(), "labels alone keep the axes");

            for (int i = 0; i < 3; ++i)
            {
                values.add (juce::var());
                p.props = ccProps (ccList ({ "A", "B", "C" }), ccList ({ ccSeries ("S", values) }));
                c.update (p, ctx);
                c.setBounds (0, 0, 400, c.getPreferredHeight (400));
                expectEquals (c.chartData().seriesCount(), 1, "the null series is a series");
                expect (c.yTicks().size() == 1 && std::abs (c.yTicks()[0]) < 1e-12, "one tick at 0");
                expect (! c.legendEntryBounds (0).isEmpty(), "legend entry");
                const auto plot = c.plotBounds();
                expect (plot.getWidth() > 0 && plot.getHeight() > 0 && std::isfinite (plot.getX()));
                ccPaint (c);
            }
            c.hoverAt (c.plotBounds().getCentre());
            expect (c.tooltipText().size() == 2 && c.tooltipText()[1].contains ("No data"));
        }

        beginTest ("emptyDataShowsNoDataAvailable");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light);
            CoreTestChart c;
            c.setLookAndFeel (&light);
            c.setData ({});
            c.setBounds (0, 0, 400, c.getPreferredHeight (400));
            expect (c.showsEmptyState());
            expect (c.yTicks().empty());
            const auto img = ccPaint (c);
            const auto band = juce::Rectangle<int> (0, c.getHeight() / 2 - 10, 400, 20);
            int inked = 0;
            for (auto m : ccMask (img, band, theme::themeOf (c).panel))
                inked += m ? 1 : 0;
            expect (inked > 30, "the text is drawn in the middle");
            c.setLookAndFeel (nullptr);
        }

        beginTest ("hoverAndHiddenSurvive1000Reparses");
        {
            CoreTestChart c;
            ComponentProps p;
            RenderContext ctx;
            auto props = [] { return ccProps (ccList ({ "A", "B", "C" }), ccList ({ ccSeries ("S1", ccList ({ 1, 2, 3 })),
                                                                                       ccSeries ("S2", ccList ({ 4, 5, 6 })) })); };
            p.props = props();
            c.update (p, ctx);
            c.setBounds (0, 0, 400, c.getPreferredHeight (400));
            c.hoverAt (c.plotBounds().getCentre());
            expect (c.toggleSeries (1));
            const auto before = c.hoverTarget().index;
            const auto tip = c.tooltipBounds();

            for (int i = 0; i < 1000; ++i)
            {
                p.props = props();
                c.update (p, ctx);
            }

            expectEquals (c.hoverTarget().index, before);
            expect (c.isHidden (1) && ! c.isHidden (0));
            expect (c.tooltipBounds() == tip);
        }

        beginTest ("chart height: 296, a requested height, 180 in a composite body");
        {
            CoreTestChart c;
            ComponentProps p;
            RenderContext ctx;
            p.props = ccProps (ccList ({ "A" }), ccList ({ ccSeries ("S", ccList ({ 1 })) }));
            c.update (p, ctx);
            expectEquals (c.chartHeight(), 296);
            p.props.getDynamicObject()->setProperty ("height", 220);
            c.update (p, ctx);
            expectEquals (c.chartHeight(), 220);
            ctx.cardSlot = CardSlot::compositeBody;
            c.update (p, ctx);
            expectEquals (c.chartHeight(), 180);
        }
    }

    void themeTests()
    {
        beginTest ("themeSwitchKeepsTooltip");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light), dark (theme::Theme::dark);
            CoreTestChart c;
            c.setLookAndFeel (&light);
            c.setData (ccData (2));
            c.setBounds (0, 0, 400, c.getPreferredHeight (400));
            c.hoverAt (c.plotBounds().getCentre());
            const auto tip = c.tooltipBounds();
            auto img = ccPaint (c);
            const juce::Point<int> inside (tip.getX() + 3, tip.getCentreY());
            expect (ccNear (img.getPixelAt (inside.x, inside.y), theme::tokensFor (theme::Theme::light).field, 2));

            c.setLookAndFeel (&dark);
            expect (c.hoverTarget().valid() && c.tooltipBounds() == tip, "the same tooltip stays open");
            img = ccPaint (c);
            expect (ccNear (img.getPixelAt (inside.x, inside.y), theme::tokensFor (theme::Theme::dark).field, 2), "in the new tokens");
            c.setLookAndFeel (nullptr);
        }

        beginTest ("themeSwitchRebuildsChartCaches");
        {
            theme::OpenUILookAndFeel light (theme::Theme::light), dark (theme::Theme::dark);
            CoreTestChart c;
            c.setLookAndFeel (&light);
            c.setData (ccData (2));
            c.setBounds (0, 0, 400, c.getPreferredHeight (400));
            c.toggleSeries (1);
            ccPaint (c);
            expect (c.cached && c.cachedColour == theme::tokensFor (theme::Theme::light).chart[4]);
            const auto drops = c.drops;

            c.setLookAndFeel (&dark);
            expect (c.drops > drops && ! c.cached, "the subclass's dropThemeCaches ran");
            expect (c.seriesColour (0) == theme::tokensFor (theme::Theme::dark).chart[4], "the dark palette entry");
            expect (c.isHidden (1), "hidden series kept");
            ccPaint (c);
            expect (c.cached && c.cachedColour == theme::tokensFor (theme::Theme::dark).chart[4], "rebuilt in the dark palette");

            c.repaint();
            const auto after = c.drops;
            ccPaint (c);
            expectEquals (c.drops, after, "a repaint alone is not a theme switch");
            c.setLookAndFeel (nullptr);
        }
    }

    void markTests()
    {
        beginTest ("seriesDrawnWithTheirMarks");

        // Two flat series: series 0 at 10, series 1 at 30, so each line is a horizontal run of its own.
        ChartData flat;
        flat.categories = { "A", "B", "C" };
        flat.series = { "One", "Two" };
        flat.values = { { 10.0, 10.0, 10.0 }, { 30.0, 30.0, 30.0 } };

        for (auto which : { theme::Theme::highContrast, theme::Theme::light })
        {
            const bool contrast = which == theme::Theme::highContrast;
            theme::OpenUILookAndFeel look (which);
            const auto ground = theme::tokensFor (which).panel;

            CoreTestChart line (CoreTestChart::Kind::line);
            line.setLookAndFeel (&look);
            line.setData (flat);
            line.setBounds (0, 0, 400, line.getPreferredHeight (400));
            auto img = ccPaint (line);
            const auto plot = line.plotBounds();

            // sample between the first two points, away from the markers
            const auto x0 = (int) line.categoryCentre (0, plot) + 10, x1 = (int) line.categoryCentre (1, plot) - 10;
            double cover[2] {};
            for (int s = 0; s < 2; ++s)
            {
                double best = 0.0;
                for (int y = (int) plot.getY(); y < (int) plot.getBottom(); ++y)
                {
                    // only rows where this series' colour is present
                    int hits = 0;
                    for (int x = x0; x < x1; ++x)
                        hits += ccNear (img.getPixelAt (x, y), line.seriesColour (s), 30) ? 1 : 0;
                    best = std::max (best, (double) hits / (x1 - x0));
                }
                cover[s] = best;
            }

            if (contrast)
                expect (std::abs (cover[0] - cover[1]) > 0.2, "two lines, two dash patterns: " + juce::String (cover[0]) + " / " + juce::String (cover[1]));
            else
                expect (cover[0] > 0.95 && cover[1] > 0.95, "light: solid lines");

            // the swatch strip only: 16 px is the plain swatch and its gap, and most of a marked swatch, before any text
            const auto m0 = ccMask (img, line.legendEntryBounds (0).withWidth (16), ground);
            const auto m1 = ccMask (img, line.legendEntryBounds (1).withWidth (16), ground);
            if (contrast)
                expect (ccDiffer (m0, m1) > 6, "legend swatches show different marks");
            else
                expect (ccDiffer (m0, m1) <= 2, "light: the same round swatch");

            CoreTestChart bar (CoreTestChart::Kind::bar);
            bar.setLookAndFeel (&look);
            ChartData even = flat;
            even.values = { { 30.0, 30.0, 30.0 }, { 30.0, 30.0, 30.0 } };
            bar.setData (even);
            bar.setBounds (0, 0, 400, bar.getPreferredHeight (400));
            img = ccPaint (bar);
            const auto bplot = bar.plotBounds();
            const auto slot = bar.slotWidth (bplot);
            const auto bx = bar.categoryCentre (0, bplot);
            const auto top = (int) bplot.getCentreY() - 20;
            const auto barArea = [&] (int s)
            {
                const auto x = (int) std::ceil (bx - slot * 0.45f + (float) s * slot * 0.45f) + 1;
                return juce::Rectangle<int> (x, top, (int) (slot * 0.4f) - 2, 40);
            };
            // within a bar, which pixels are the panel colour (the pattern), colour-free
            std::vector<bool> b[2];
            for (int s = 0; s < 2; ++s)
                for (int y = barArea (s).getY(); y < barArea (s).getBottom(); ++y)
                    for (int x = barArea (s).getX(); x < barArea (s).getRight(); ++x)
                        b[s].push_back (ccNear (img.getPixelAt (x, y), bar.seriesColour (s), 40));
            if (contrast)
                expect (ccDiffer (b[0], b[1]) > 20, "two bars, two patterns");
            else
                expect (ccDiffer (b[0], b[1]) == 0, "light: plain fills");

            line.setLookAndFeel (nullptr);
            bar.setLookAndFeel (nullptr);
        }
    }
};

static ChartCoreTests chartCoreTests;
