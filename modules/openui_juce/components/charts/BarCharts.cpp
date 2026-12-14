#include "BarCharts.h"
#include "ChartFrameParts.h"

#include <algorithm>
#include <cmath>

// BarChart (vertical bars) and what both bar charts share, plus the Series part and the registration. Numbers cite the
// reference: docs/plans/research/m5-reference-behaviour.md section 1 (BarChart) and 6 (Series). The horizontal chart is in
// HorizontalBarChart.cpp. Ours (not the reference's): the series marks on the bars (fillSeries) and the rulings in
// docs/plans/m5-rulings-charts.md R-C12 to R-C16.
namespace openui::render::charts
{
    using namespace frameparts;

    namespace
    {
        /** Series: data only, as Col is to Table (Table.cpp). It draws nothing and takes no height; the chart that mounts it
            hides it and reads its values from its own `series` prop. */
        class BarSeriesPart final : public RenderedComponent
        {
        public:
            void update (const ComponentProps&, const RenderContext&) override {}
            int getPreferredHeight (int) override  { return 0; }
            int getPreferredWidth (int) override   { return 0; }
        };

        bool barIsZero (double v)  { return std::fpclassify (v) == FP_ZERO; }
    }

    //==================================================================================================================
    // BarFrame

    BarFrame::BarFrame (bool horizontalBars) : horizontal (horizontalBars)
    {
        legendStyle = LegendStyle::row;
        cartesian = ! horizontalBars;               // the horizontal chart draws its own value axis and category labels
        compactInCompositeBody = ! horizontalBars;  // Area, Bar and Line take 180 in a composite body, HorizontalBar does not
    }

    void BarFrame::update (const ComponentProps& p, const RenderContext& ctx)
    {
        stacked = p.props["variant"].toString() == "stacked";   // before the data: it decides the value extent
        applyCartesianProps (p, ctx);
    }

    void BarFrame::setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children)
    {
        remountSlot (*this, seriesParts, children);

        for (auto& part : seriesParts)
            if (part != nullptr)
                part->setVisible (false);   // a Series draws nothing
    }

    std::vector<int> BarFrame::visibleSeries() const
    {
        std::vector<int> out;

        for (int s = 0; s < chartData().seriesCount(); ++s)
            if (! isHidden (s))
                out.push_back (s);

        return out;
    }

    std::pair<double, double> BarFrame::valueExtent() const
    {
        auto extent = ChartFrame::valueExtent();

        if (stacked)
        {
            // utils/yDomain.ts: per row, positives sum upward and negatives downward, over the visible series (BarChart.tsx:106)
            const auto& d = chartData();
            double lo = 0.0, hi = 0.0;

            for (int r = 0; r < d.rows(); ++r)
            {
                double up = 0.0, down = 0.0;

                for (auto s : visibleSeries())
                {
                    const auto& column = d.values[(size_t) s];
                    const auto v = r < (int) column.size() ? column[(size_t) r].value_or (0.0) : 0.0;
                    (v < 0.0 ? down : up) += v;
                }

                lo = std::min (lo, down);
                hi = std::max (hi, up);
            }

            extent = { lo, hi };
        }

        // R-C12: a flat domain (no series, or every value 0) would divide by zero in the scale; show 0 to 1 instead
        return extent.second > extent.first ? extent : std::pair { 0.0, 1.0 };
    }

    std::vector<BarFrame::Segment> BarFrame::segmentsFor (int row) const
    {
        const auto& d = chartData();
        std::vector<Segment> out;
        double up = 0.0, down = 0.0;

        for (auto s : visibleSeries())
        {
            const auto& column = d.values[(size_t) s];
            const auto v = row < (int) column.size() ? column[(size_t) row].value_or (0.0) : 0.0;   // Number(v) || 0
            Segment seg { s, 0.0, v, ! barIsZero (v) };

            if (stacked)
            {
                auto& run = v < 0.0 ? down : up;
                seg.from = run;
                seg.to = run + v;
                run = seg.to;
                seg.rounded = false;
            }

            out.push_back (seg);
        }

        if (stacked)
        {
            // only the outermost segment of each sign rounds its far end; a zero never does (R-C13)
            int lastUp = -1, lastDown = -1;

            for (int i = 0; i < (int) out.size(); ++i)
            {
                const auto v = out[(size_t) i].to - out[(size_t) i].from;

                if (v > 0.0)
                    lastUp = i;
                else if (v < 0.0)
                    lastDown = i;
            }

            for (auto i : { lastUp, lastDown })
                if (i >= 0)
                    out[(size_t) i].rounded = true;
        }

        return out;
    }

    std::vector<TooltipItem> BarFrame::tooltipItems (HoverTarget target) const
    {
        const auto& d = chartData();
        std::vector<TooltipItem> items;

        if (target.index < 0 || target.index >= d.rows())
            return items;

        for (auto s : visibleSeries())
        {
            const auto& column = d.values[(size_t) s];
            const auto v = target.index < (int) column.size() ? column[(size_t) target.index] : std::nullopt;
            items.push_back ({ d.series[(size_t) s], tooltipValueText (v), s });
        }

        return items;
    }

    void BarFrame::paintBars (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const auto& k = theme::themeOf (*this);

        if (const auto target = hoverTarget(); target.valid())
        {
            g.setColour (k.ink.withAlpha (hoverAlpha));   // the hover highlight: $text-neutral-primary at 0.04
            g.fillRect (highlightFor (target.index, plot));
        }

        for (const auto& m : marksIn (plot))
        {
            const auto r = m.rect;

            if (r.getWidth() <= 0.0f || r.getHeight() <= 0.0f)
                continue;

            juce::Path shape;

            if (m.rounded)
            {
                const auto radius = std::min ({ barRadius, r.getWidth() / 2.0f, r.getHeight() });
                const bool negative = m.value < 0.0;
                // the end away from zero rounds: the top of a vertical positive bar, the right end of a horizontal one
                // (horizontalBarGeometry.ts :237-258: positive [0, r, r, 0], negative [r, 0, 0, r])
                const bool tl = horizontal ? negative : ! negative, tr = ! negative;
                const bool bl = negative, br = horizontal ? ! negative : negative;
                shape.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), radius, radius, tl, tr, bl, br);
            }
            else
            {
                shape.addRectangle (r);
            }

            fillSeries (g, shape, m.series);

            // the internal line: 1 px, white at 0.3 (the key ink, light in every theme), inset 6 from both ends, along the bar (R-C14)
            const auto along = horizontal ? r.getWidth() : r.getHeight();
            const auto across = horizontal ? r.getHeight() : r.getWidth();
            const auto length = along - 2.0f * lineInset;

            if (along >= lineMinLength && across >= lineMinThickness && length > 0.0f)
            {
                g.setColour (k.keyInk.withAlpha (0.3f));

                if (horizontal)
                    g.fillRect (r.getX() + lineInset, r.getCentreY() - 0.5f, length, 1.0f);
                else
                    g.fillRect (r.getCentreX() - 0.5f, r.getY() + lineInset, 1.0f, length);
            }
        }
    }

    //==================================================================================================================
    // BarChart

    BarChart::BarChart() : BarFrame (false) {}

    std::vector<BarMark> BarChart::marksIn (juce::Rectangle<float> plot) const
    {
        std::vector<BarMark> out;
        const auto rows = chartData().rows();

        if (rows == 0 || visibleSeries().empty())
            return out;

        const auto scale = yScale (plot);
        const BandScale band { rows, { plot.getX(), plot.getRight() }, 0.2, 0.1 };   // useXBandScale.ts
        const auto count = (int) visibleSeries().size();

        for (int r = 0; r < rows; ++r)
        {
            const auto bandX = band (r), bandWidth = band.bandwidth();
            const auto segments = segmentsFor (r);
            const BandScale inner { count, { bandX, bandX + bandWidth }, 0.05, 0.05 };   // BarSeries.tsx:63 .padding(0.05) sets inner and outer
            const auto slot = isStacked() ? bandWidth : inner.bandwidth();
            const auto width = std::min ((float) slot, maxBarWidth);   // DEFAULT_MAX_BAR_WIDTH, centred in its slot

            for (int k = 0; k < (int) segments.size(); ++k)
            {
                const auto& seg = segments[(size_t) k];
                const auto slotX = isStacked() ? bandX : inner (k);
                const auto y1 = (float) scale (seg.from), y2 = (float) scale (seg.to);
                const juce::Rectangle<float> rect ((float) slotX + ((float) slot - width) / 2.0f, std::min (y1, y2), width, std::abs (y2 - y1));
                out.push_back ({ r, seg.series, rect, seg.to - seg.from, seg.rounded });
            }
        }

        return out;
    }

    juce::Rectangle<float> BarChart::highlightFor (int row, juce::Rectangle<float> plot) const
    {
        const auto slot = slotWidth (plot);
        return { plot.getX() + (float) row * slot, plot.getY(), slot, plot.getHeight() };
    }

    void BarChart::paintPlot (juce::Graphics& g, juce::Rectangle<float> plot)
    {
        paintBars (g, plot);
    }

    HoverTarget BarChart::targetAt (juce::Point<float> p, juce::Rectangle<float> plot) const
    {
        const auto rows = chartData().rows();

        if (rows == 0 || ! plot.contains (p))
            return {};

        return { std::clamp ((int) ((p.x - plot.getX()) / slotWidth (plot)), 0, rows - 1), -1 };
    }

    //==================================================================================================================
    // Registration

    void registerBarCharts (ComponentRegistry& registry)
    {
        // `series` is a slot, so the Series parts are mounted (and hidden) by the chart; slotValuesForUpdates keeps the raw
        // `series` value in the props, which is what buildChartData reads (R-C12)
        auto bar = standardComponent ("BarChart", { "series" }, [] { return std::make_unique<BarChart>(); });
        bar.slotValuesForUpdates = true;
        registry.add (std::move (bar));

        auto horizontal = standardComponent ("HorizontalBarChart", { "series" }, [] { return std::make_unique<HorizontalBarChart>(); });
        horizontal.slotValuesForUpdates = true;
        registry.add (std::move (horizontal));

        registry.add (standardComponent ("Series", juce::StringArray(), [] { return std::make_unique<BarSeriesPart>(); }));
    }
}
