#include "BarCharts.h"
#include "ChartFrameParts.h"

#include <algorithm>
#include <cmath>

// HorizontalBarChart: a label above each category's bar or bars, a fixed 40 px value axis under a body that scrolls by the
// mouse wheel. Reference: docs/plans/research/m5-reference-behaviour.md section 5 (horizontalBarGeometry.ts). The value
// axis ticks, the crosshair and the scrollbar are not determined there; docs/plans/m5-rulings-charts.md R-C15 and R-C16.
namespace openui::render::charts
{
    using namespace frameparts;

    namespace
    {
        constexpr float barScrollEpsilon = 1.0e-3f;   // an offset within a thousandth of a row (or pixel) is on that boundary
    }

    HorizontalBarChart::HorizontalBarChart() : BarFrame (true) {}

    void HorizontalBarChart::update (const ComponentProps& p, const RenderContext& ctx)
    {
        BarFrame::update (p, ctx);
        wheelAccum = 0.0f;   // a partial swipe belongs to the content it was gathered on
        // ChartFrame draws no axis titles for a chart that is not cartesian, so this one keeps its own to draw (R-C15)
        xTitleText = p.props["xLabel"].isString() ? p.props["xLabel"].toString() : juce::String();
        yTitleText = p.props["yLabel"].isString() ? p.props["yLabel"].toString() : juce::String();
        repaint();
    }

    //==================================================================================================================
    // Geometry

    HorizontalBarChart::Rows HorizontalBarChart::rowsFor (juce::Rectangle<float> plot) const
    {
        Rows r;
        const auto top = plot.getY() - frameMarginTop;   // the chart's own top: the plot is trimmed by the margin
        r.body = { plot.getX(), top, plot.getWidth(), std::max (1.0f, plot.getBottom() - axisBandHeight - top) };   // chartHeight - 40
        r.axis = { plot.getX(), r.body.getBottom(), plot.getWidth(), axisBandHeight };

        const auto bars = (float) std::max (1, (int) visibleSeries().size());   // the visible series (useHorizontalBarChartOrchestrator.ts:249, R-C13)
        // horizontalBarGeometry.ts :53-61: grouped n * (16 + 10) - 10 + label + 16, stacked 16 + label + 16
        r.groupHeight = isStacked() ? barHeight + frameLine + groupPadding : bars * (barHeight + barGap) - barGap + frameLine + groupPadding;

        const auto rowCount = chartData().rows();
        r.contentHeight = (float) rowCount * r.groupHeight;

        if (rowCount == 1)
            r.contentHeight = std::max (singleRowMin, r.contentHeight);   // :68-73

        const bool overflows = r.contentHeight > r.body.getHeight();
        r.topPad = overflows ? bodyPad : (r.body.getHeight() - r.contentHeight) / 2.0f;   // :81-88
        r.maxScroll = overflows ? r.contentHeight + 2.0f * bodyPad - r.body.getHeight() : 0.0f;
        return r;
    }

    float HorizontalBarChart::scrollOffset() const
    {
        return std::clamp (scroll, 0.0f, rows().maxScroll);
    }

    void HorizontalBarChart::scrollBy (float pixels)
    {
        // research 5.3: the offset snaps to whole rows (targets i * groupHeight), the last one clamped to what the data allows
        const auto r = rows();
        const auto target = std::round ((scrollOffset() + pixels) / r.groupHeight) * r.groupHeight;
        scroll = std::clamp (target, 0.0f, r.maxScroll);
        clearHover();   // the row under a still pointer has changed
        repaint();
    }

    void HorizontalBarChart::resized()
    {
        BarFrame::resized();
        wheelAccum = 0.0f;   // and to the size
    }

    void HorizontalBarChart::scrollRows (int count)
    {
        const auto r = rows();
        const auto now = scrollOffset() / r.groupHeight;
        // down: the next boundary below; up: the next boundary above, so the clamped end (between two rows) steps to its row above
        const auto from = count > 0 ? std::floor (now + barScrollEpsilon) : std::ceil (now - barScrollEpsilon);
        scroll = std::clamp ((from + (float) count) * r.groupHeight, 0.0f, r.maxScroll);
        clearHover();
        repaint();
    }

    void HorizontalBarChart::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
    {
        const auto before = scrollOffset();
        const auto maxScroll = rows().maxScroll;
        // JUCE: with isReversed false a negative deltaY is the wheel pushed down, which shows later rows
        const auto down = wheel.isReversed ? wheel.deltaY : -wheel.deltaY;
        // the chart uses the event when it can still scroll that way: a sideways swipe (no deltaY), a chart that fits
        // and an end already reached are the parent's
        const bool atEnd = down > 0.0f ? before >= maxScroll - barScrollEpsilon : before <= barScrollEpsilon;
        const bool used = maxScroll > 0.0f && down != 0.0f && ! atEnd;

        if (! used)
            wheelAccum = 0.0f;
        else
        {
            if (! wheel.isSmooth)
            {
                scrollRows (down > 0.0f ? 1 : -1);   // a notch is one row
            }
            else
            {
                if ((wheelAccum > 0.0f) != (down > 0.0f))
                    wheelAccum = 0.0f;   // the other way: start again

                wheelAccum += down;

                if (std::abs (wheelAccum) >= wheelThreshold)   // a swipe steps a row each time it adds up to the threshold
                {
                    scrollRows (wheelAccum > 0.0f ? 1 : -1);
                    wheelAccum = 0.0f;
                }
            }
        }

        if (! used)
            BarFrame::mouseWheelMove (e, wheel);   // the panel gets what the chart cannot use
    }

    const std::vector<juce::String>& HorizontalBarChart::truncatedLabels (float width, const juce::Font& font) const
    {
        const auto& categories = chartData().categories;

        if (! labelCache.valid || ! juce::exactlyEqual (labelCache.width, width) || labelCache.source != categories)
        {
            labelCache.cut.clear();

            for (const auto& c : categories)
                labelCache.cut.push_back (truncateToWidth (c, width, font));

            labelCache.source = categories;
            labelCache.width = width;
            labelCache.valid = true;
        }

        return labelCache.cut;
    }

    float HorizontalBarChart::rowTop (int row, const Rows& r) const
    {
        return r.body.getY() + r.topPad + (float) row * r.groupHeight - scrollOffset();   // :84, no centring in the 80 floor
    }

    LinearScale HorizontalBarChart::valueScale (juce::Rectangle<float> plot) const
    {
        const auto [lo, hi] = valueExtent();
        const auto domain = LinearScale { { lo, hi }, { 0.0, 1.0 } }.nice().domain;
        const auto left = plot.getX() + axisInset;   // room for the end tick labels (R-C15)
        return { domain, { (double) left, (double) std::max (left + 1.0f, plot.getRight() - axisInset) } };
    }

    std::vector<BarMark> HorizontalBarChart::marksIn (juce::Rectangle<float> plot) const
    {
        std::vector<BarMark> out;
        const auto rowCount = chartData().rows();

        if (rowCount == 0 || visibleSeries().empty())
            return out;

        const auto layout = rowsFor (plot);
        const auto scale = valueScale (plot);

        for (int r = 0; r < rowCount; ++r)
        {
            const auto barsTop = rowTop (r, layout) + frameLine;   // the label sits above the bar

            const auto segments = segmentsFor (r);

            for (int k = 0; k < (int) segments.size(); ++k)
            {
                const auto& seg = segments[(size_t) k];
                const auto x1 = (float) scale (seg.from), x2 = (float) scale (seg.to);
                const auto y = barsTop + (isStacked() ? 0.0f : (float) k * (barHeight + barGap));
                out.push_back ({ r, seg.series, { std::min (x1, x2), y, std::abs (x2 - x1), barHeight }, seg.to - seg.from, seg.rounded });
            }
        }

        return out;
    }

    juce::Rectangle<float> HorizontalBarChart::highlightFor (int row, juce::Rectangle<float> plot) const
    {
        const auto layout = rowsFor (plot);
        return { plot.getX(), rowTop (row, layout), plot.getWidth(), layout.groupHeight };
    }

    HoverTarget HorizontalBarChart::targetAt (juce::Point<float> p, juce::Rectangle<float> plot) const
    {
        const auto rowCount = chartData().rows();
        const auto layout = rowsFor (plot);

        if (rowCount == 0 || ! layout.body.contains (p))
            return {};

        const auto index = (int) std::floor ((p.y - rowTop (0, layout)) / layout.groupHeight);
        return index >= 0 && index < rowCount ? HoverTarget { index, -1 } : HoverTarget {};
    }

    //==================================================================================================================
    // Painting

    void HorizontalBarChart::paintPlot (juce::Graphics& g, juce::Rectangle<float> plot)
    {
        const auto layout = rowsFor (plot);
        const auto scale = valueScale (plot);
        const auto ticks = scale.ticks (tickCountFor (plot.getWidth()));
        const auto font = chartLabelFont();
        const bool spansNegative = scale.domain[0] < 0.0;

        {
            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (layout.body.getSmallestIntegerContainer());

            for (auto t : ticks)   // the dashed grid, upright this time; the zero line is solid when the domain spans negatives
            {
                const auto x = std::round ((float) scale (t)) + 0.5f;
                paintGridLine (g, { x, layout.body.getY(), x, layout.body.getBottom() }, spansNegative && std::fpclassify (t) == FP_ZERO);
            }

            paintBars (g, plot);

            g.setFont (font);
            g.setColour (theme::secondaryInkOf (*this));
            const auto& labels = truncatedLabels (plot.getWidth(), font);

            for (int r = 0; r < chartData().rows(); ++r)
                g.drawText (labels[(size_t) r],
                            juce::Rectangle<float> (plot.getX(), rowTop (r, layout), plot.getWidth(), frameLine),
                            juce::Justification::centredLeft, false);
        }

        g.setFont (font);
        g.setColour (theme::secondaryInkOf (*this));

        for (auto t : ticks)
            g.drawText (formatTick (t), juce::Rectangle<float> ((float) scale (t) - 30.0f, layout.axis.getY() + 4.0f, 60.0f, frameLine),
                        juce::Justification::centredTop, false);

        if (yTitleText.isNotEmpty())
            g.drawText (yTitleText, juce::Rectangle<float> (0.0f, 0.0f, plot.getWidth(), frameLine), juce::Justification::centredLeft, true);

        if (xTitleText.isNotEmpty())
            g.drawText (xTitleText, juce::Rectangle<float> (plot.getX(), plot.getBottom() + 4.0f, plot.getWidth(), frameLine),
                        juce::Justification::centred, true);
    }
}
