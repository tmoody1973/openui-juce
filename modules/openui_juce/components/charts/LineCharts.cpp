#include "LineCharts.h"

#include <algorithm>
#include <cmath>

// LineChart and AreaChart. Numbers cite the reference: docs/plans/research/m5-reference-behaviour.md section 2 (LineChart) and
// 3 (AreaChart). Ours (not the reference's): the series marks on the points (drawMarker) and rulings R-C17 and R-C18 in
// docs/plans/m5-rulings-charts.md.
namespace openui::render::charts
{
    namespace
    {
        constexpr float lnFillTopOpacity = 0.6f;       // GradientDefs.tsx: stop at 5%
        constexpr float lnFillTopStop = 0.05f, lnFillBottomStop = 0.95f;

        std::vector<juce::Point<double>> lnReversed (std::vector<juce::Point<double>> points)
        {
            std::reverse (points.begin(), points.end());
            return points;
        }
    }

    //==================================================================================================================
    // LineAreaFrame

    LineAreaFrame::LineAreaFrame (bool areaChart) : area (areaChart)
    {
        legendStyle = LegendStyle::row;
        compactInCompositeBody = true;   // Area, Bar and Line take 180 in a composite body
    }

    void LineAreaFrame::update (const ComponentProps& p, const RenderContext& ctx)
    {
        const auto variant = p.props["variant"].toString();
        curveKind = variant == "linear" ? Curve::linear : variant == "step" ? Curve::step : Curve::monotoneX;   // natural: curveMonotoneX
        applyCartesianProps (p, ctx);
        repaint();
    }

    void LineAreaFrame::setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children)
    {
        remountSlot (*this, seriesParts, children);

        for (auto& part : seriesParts)
            if (part != nullptr)
                part->setVisible (false);   // a Series draws nothing
    }

    std::vector<int> LineAreaFrame::visibleSeries() const
    {
        std::vector<int> out;

        for (int s = 0; s < chartData().seriesCount(); ++s)
            if (! isHidden (s))
                out.push_back (s);

        return out;
    }

    std::pair<double, double> LineAreaFrame::valueExtent() const
    {
        auto extent = ChartFrame::valueExtent();

        if (area)
        {
            // utils/yDomain.ts: running totals over the visible series (AreaChart.tsx:128-134), so hiding one rescales
            const auto& d = chartData();
            double lo = 0.0, hi = 0.0;

            for (int r = 0; r < d.rows(); ++r)
            {
                double total = 0.0;

                for (auto s : visibleSeries())
                {
                    const auto& column = d.values[(size_t) s];
                    total += r < (int) column.size() ? column[(size_t) r].value_or (0.0) : 0.0;
                    lo = std::min (lo, total);
                    hi = std::max (hi, total);
                }
            }

            extent = { lo, hi };
        }

        // R-C12: a flat domain would divide by zero in the scale; show 0 to 1 instead
        return extent.second > extent.first ? extent : std::pair { 0.0, 1.0 };
    }

    PointScale LineAreaFrame::xScale (juce::Rectangle<float> plot) const
    {
        const auto half = slotWidth (plot) / 2.0f;   // useXScale.ts: scalePoint over [w/2, W - w/2], padding 0
        return { chartData().rows(), { plot.getX() + half, plot.getRight() - half }, 0.0 };
    }

    float LineAreaFrame::categoryCentre (int index, juce::Rectangle<float> plot) const
    {
        return (float) xScale (plot) (index);
    }

    std::vector<LineAreaFrame::Level> LineAreaFrame::levelsFor (int series) const
    {
        const auto& d = chartData();
        std::vector<Level> out;

        if (series < 0 || series >= d.seriesCount() || isHidden (series))
            return out;

        for (int r = 0; r < d.rows(); ++r)
        {
            double below = 0.0;

            if (area)
                for (int s = 0; s < series; ++s)
                    if (! isHidden (s))   // running totals over the drawn series only (research 0.3)
                        below += r < (int) d.values[(size_t) s].size() ? d.values[(size_t) s][(size_t) r].value_or (0.0) : 0.0;

            const auto& column = d.values[(size_t) series];
            const auto v = r < (int) column.size() ? column[(size_t) r] : std::nullopt;
            out.push_back ({ v ? std::optional<double> (below + *v) : std::nullopt, below });
        }

        return out;
    }

    std::vector<juce::Point<double>> LineAreaFrame::pointsIn (int series, juce::Rectangle<float> plot) const
    {
        const auto levels = levelsFor (series);
        std::vector<juce::Point<double>> out;

        if (levels.empty())
            return out;

        const auto x = xScale (plot);
        const auto y = yScale (plot);

        for (int r = 0; r < (int) levels.size(); ++r)
            out.push_back (levels[(size_t) r].top ? juce::Point<double> { x (r), y (*levels[(size_t) r].top) } : nullPoint());

        return out;
    }

    std::vector<juce::Point<double>> LineAreaFrame::pointsFor (int series) const  { return pointsIn (series, plotBounds()); }

    juce::Path LineAreaFrame::edgePath (int series) const
    {
        const auto plot = plotBounds();
        return area ? unbrokenEdge (series, plot) : (pointsIn (series, plot).empty() ? juce::Path() : linePath (pointsIn (series, plot), curveKind));
    }

    std::vector<int> LineAreaFrame::loneRowsOf (int series, const std::vector<juce::Point<double>>& points) const
    {
        std::vector<int> out;

        if (area && curveKind == Curve::step)
            return out;   // a lone step point is a half-slot band either side, with no dot (AreaSeries.tsx:47-51)

        const auto defined = [&] (int i) { return i >= 0 && i < (int) points.size() && ! isNullPoint (points[(size_t) i]); };

        for (int i = 0; i < (int) points.size(); ++i)
            if (defined (i) && ! defined (i - 1) && ! defined (i + 1))
                out.push_back (i);

        juce::ignoreUnused (series);
        return out;
    }

    std::vector<int> LineAreaFrame::lonePointRows (int series) const  { return loneRowsOf (series, pointsFor (series)); }

    /** An area's edge: the running total of every row through the chart's curve, a missing value adding 0, so the line dips to
        the total below at a gap. It is clipped to the runs when painted (AreaSeries.tsx:85-105, 227-233). */
    juce::Path LineAreaFrame::unbrokenEdge (int series, juce::Rectangle<float> plot) const
    {
        const auto levels = levelsFor (series);

        if (levels.empty())
            return {};

        const auto x = xScale (plot);
        const auto y = yScale (plot);
        std::vector<juce::Point<double>> top;

        for (int r = 0; r < (int) levels.size(); ++r)
            top.push_back ({ x (r), y (levels[(size_t) r].top.value_or (levels[(size_t) r].base)) });

        return linePath (top, curveKind);
    }

    std::vector<std::pair<float, float>> LineAreaFrame::runsIn (int series, juce::Rectangle<float> plot) const
    {
        std::vector<std::pair<float, float>> runs;

        if (! area)
            return runs;

        const auto levels = levelsFor (series);
        const auto x = xScale (plot);
        const int last = (int) levels.size() - 1;
        const bool step = curveKind == Curve::step;
        int start = -1;

        for (int i = 0; i <= last; ++i)   // AreaSeries.tsx stackedVisibility
        {
            const bool on = levels[(size_t) i].top.has_value();

            if (on && start < 0)
                start = i;

            if (start >= 0 && (! on || i == last))
            {
                const int end = on ? i : i - 1;

                if (step)
                {
                    const auto x0 = start > 0 ? (x (start - 1) + x (start)) / 2.0 : x (start);
                    const auto x1 = end < last ? (x (end) + x (end + 1)) / 2.0 : x (end);
                    runs.push_back ({ (float) x0, (float) x1 });
                }
                else if (start != end)
                {
                    runs.push_back ({ (float) x (start), (float) x (end) });
                }

                start = -1;
            }
        }

        return runs;
    }

    std::vector<std::pair<float, float>> LineAreaFrame::clipRuns (int series) const  { return runsIn (series, plotBounds()); }

    juce::Path areaFillPath (const std::vector<juce::Point<double>>& top, const std::vector<juce::Point<double>>& base, Curve curve)
    {
        // d3.area: the top edge left to right, then the base edge right to left, both through the curve
        auto path = linePath (top, curve);
        const auto back = linePath (lnReversed (base), curve);
        juce::Path::Iterator it (back);   // juce_Path.h:732

        while (it.next())
        {
            switch (it.elementType)
            {
                case juce::Path::Iterator::startNewSubPath:  path.lineTo (it.x1, it.y1); break;
                case juce::Path::Iterator::lineTo:           path.lineTo (it.x1, it.y1); break;
                case juce::Path::Iterator::quadraticTo:      path.quadraticTo (it.x1, it.y1, it.x2, it.y2); break;
                case juce::Path::Iterator::cubicTo:          path.cubicTo (it.x1, it.y1, it.x2, it.y2, it.x3, it.y3); break;
                case juce::Path::Iterator::closePath:        break;
            }
        }

        path.closeSubPath();
        return path;
    }

    /** One fill per area series: the whole stacked band through every row, as the reference builds it, clipped to the runs when
        painted. None when no run has a drawn band. */
    std::vector<juce::Path> LineAreaFrame::fillsIn (int series, juce::Rectangle<float> plot) const
    {
        std::vector<juce::Path> out;

        if (! area || runsIn (series, plot).empty())
            return out;

        const auto levels = levelsFor (series);
        const auto x = xScale (plot);
        const auto y = yScale (plot);
        std::vector<juce::Point<double>> top, base;

        for (int r = 0; r < (int) levels.size(); ++r)
        {
            top.push_back ({ x (r), y (levels[(size_t) r].top.value_or (levels[(size_t) r].base)) });
            base.push_back ({ x (r), y (levels[(size_t) r].base) });
        }

        out.push_back (areaFillPath (top, base, curveKind));
        return out;
    }

    std::vector<juce::Path> LineAreaFrame::areaFills (int series) const  { return fillsIn (series, plotBounds()); }

    //==================================================================================================================
    // Painting and hover

    void LineAreaFrame::drawActiveDot (juce::Graphics& g, juce::Point<float> centre, int series) const
    {
        // LineDotCrosshair.tsx:200-201 and charts.css: an outer r 4 disc in $foreground with a 1 px border-default stroke, an inner
        // r 2 dot in the series colour
        const auto& k = theme::themeOf (*this);
        g.setColour (k.panel);
        g.fillEllipse (centre.x - activeDotRadius, centre.y - activeDotRadius, 2.0f * activeDotRadius, 2.0f * activeDotRadius);
        g.setColour (k.border);
        g.drawEllipse (centre.x - activeDotRadius, centre.y - activeDotRadius, 2.0f * activeDotRadius, 2.0f * activeDotRadius, 1.0f);
        g.setColour (seriesColour (series));
        g.fillEllipse (centre.x - activeDotInnerRadius, centre.y - activeDotInnerRadius, 2.0f * activeDotInnerRadius, 2.0f * activeDotInnerRadius);
    }

    void LineAreaFrame::paintPlot (juce::Graphics& g, juce::Rectangle<float> plot)
    {
        const auto target = hoverTarget();

        for (auto s : visibleSeries())
        {
            const auto points = pointsIn (s, plot);

            if (area)
            {
                const auto fills = fillsIn (s, plot);
                const auto runs = runsIn (s, plot);

                if (! fills.empty() && ! runs.empty())
                {
                    juce::Graphics::ScopedSaveState state (g);
                    juce::Path clip;   // the runs, 1 px wider each side for the stroke, over any height (AreaSeries.tsx:220-224)

                    for (const auto& [x0, x1] : runs)
                        clip.addRectangle (x0 - 1.0f, -1.0e4f, x1 - x0 + 2.0f, 2.0e4f);

                    g.reduceClipRegion (clip, {});
                    const auto box = fills.front().getBounds();   // the whole unbroken stacked path, clipped rows included
                    const auto colour = seriesColour (s);

                    if (box.getHeight() > 0.0f)
                    {
                        // the gradient runs over the path's bounding box: 0.6 at 5%, 0 at 95% (the SVG default is objectBoundingBox)
                        g.setGradientFill (juce::ColourGradient::vertical (colour.withAlpha (lnFillTopOpacity), box.getY() + lnFillTopStop * box.getHeight(),
                                                                           colour.withAlpha (0.0f), box.getY() + lnFillBottomStop * box.getHeight()));   // juce_ColourGradient.h:111
                        g.fillPath (fills.front());
                    }

                    strokeSeries (g, unbrokenEdge (s, plot), s, strokeWidth);
                }
            }
            else if (const auto edge = points.empty() ? juce::Path() : linePath (points, curveKind); ! edge.isEmpty())
            {
                strokeSeries (g, edge, s, strokeWidth);
            }

            const auto lone = loneRowsOf (s, points);

            for (int r = 0; r < (int) points.size(); ++r)
            {
                if (isNullPoint (points[(size_t) r]))
                    continue;

                const auto at = juce::Point<float> ((float) points[(size_t) r].x, (float) points[(size_t) r].y);
                const bool hovered = target.valid() && target.index == r;

                if (hovered)
                    drawActiveDot (g, at, s);
                else if (! markIsPlain (s) || std::find (lone.begin(), lone.end(), r) != lone.end())
                    drawMarker (g, at, s, dotRadius);   // a lone point stays visible; a marked series shows its mark on every point
            }
        }
    }

    HoverTarget LineAreaFrame::targetAt (juce::Point<float> p, juce::Rectangle<float> plot) const
    {
        const auto rows = chartData().rows();

        if (rows == 0 || ! plot.contains (p))
            return {};

        const auto x = xScale (plot);
        const auto step = x.step();   // findNearestDataIndex: the closest point along x
        const auto index = step > 0.0 ? (int) std::lround ((p.x - x (0)) / step) : 0;
        return { std::clamp (index, 0, rows - 1), -1 };
    }

    std::vector<TooltipItem> LineAreaFrame::tooltipItems (HoverTarget target) const
    {
        const auto& d = chartData();
        std::vector<TooltipItem> items;

        if (target.index < 0 || target.index >= d.rows())
            return items;

        for (auto s : visibleSeries())
        {
            const auto& column = d.values[(size_t) s];
            const auto v = target.index < (int) column.size() ? column[(size_t) target.index] : std::nullopt;
            items.push_back ({ d.series[(size_t) s], tooltipValueText (v), s });   // the series' own value, not the stacked total
        }

        return items;
    }

    //==================================================================================================================
    // Registration

    void registerLineCharts (ComponentRegistry& registry)
    {
        // `series` is a slot, so the Series parts are mounted (and hidden) by the chart; slotValuesForUpdates keeps the raw
        // `series` value in the props, which is what buildChartData reads (R-C12). Series itself is registered with the bar charts.
        auto line = standardComponent ("LineChart", { "series" }, [] { return std::make_unique<LineChart>(); });
        line.slotValuesForUpdates = true;
        registry.add (std::move (line));

        auto areaChart = standardComponent ("AreaChart", { "series" }, [] { return std::make_unique<AreaChart>(); });
        areaChart.slotValuesForUpdates = true;
        registry.add (std::move (areaChart));
    }
}
