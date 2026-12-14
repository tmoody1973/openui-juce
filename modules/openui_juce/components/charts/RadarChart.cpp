#include "RoundCharts.h"
#include "ChartFrameParts.h"

// RadarChart (task 1.5, MOO-949). Part of the round charts unity unit: RoundCharts.cpp is included first and supplies the
// helpers (rnd*, rndWrap) and the frameparts using-directive. Rulings R-C19 and R-C25, docs/plans/m5-rulings-charts.md.
namespace openui::render::charts
{
    //==================================================================================================================
    // RadarChart

    RadarChart::RadarChart()
    {
        legendStyle = LegendStyle::row;
        cartesian = false;
    }

    void RadarChart::update (const ComponentProps& p, const RenderContext& ctx)
    {
        applyCartesianProps (p, ctx);
        repaint();
    }

    void RadarChart::setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children)
    {
        remountSlot (*this, seriesParts, children);

        for (auto& part : seriesParts)
            if (part != nullptr)
                part->setVisible (false);   // a Series draws nothing
    }

    juce::Rectangle<float> RadarChart::chartAreaIn (juce::Rectangle<float> plot) const  { return plot.withTop (plot.getY() - frameMarginTop); }

    juce::Rectangle<float> RadarChart::chartArea() const  { return chartAreaIn (plotBounds()); }

    float RadarChart::chartSize() const
    {
        const auto area = chartArea();
        return std::max (150.0f, std::min ({ 500.0f, area.getWidth(), area.getHeight() }));   // useRadarChartOrchestrator.ts:85
    }

    juce::Point<float> RadarChart::centre() const
    {
        const auto area = chartArea();
        // the label layout's container is at least the chart's size wide; its left edge is the chart's
        return { area.getX() + std::max (area.getWidth(), chartSize()) / 2.0f, area.getCentreY() };
    }

    float RadarChart::maxRadius() const  { return chartSize() * maxShare; }

    std::vector<int> RadarChart::visibleSeries() const
    {
        std::vector<int> out;

        for (int s = 0; s < chartData().seriesCount(); ++s)
            if (! isHidden (s))
                out.push_back (s);

        return out;
    }

    double RadarChart::maxValue() const
    {
        double best = 0.0;   // :94-103: Number (row[key]) || 0, over the visible series

        for (auto s : visibleSeries())
            for (const auto& v : chartData().values[(size_t) s])
                best = std::max (best, v.value_or (0.0));

        return best;
    }

    std::vector<float> RadarChart::ringRadii() const
    {
        std::vector<float> out;

        for (int i = 0; i < rings; ++i)
            out.push_back ((float) (i + 1) / (float) rings * maxRadius());   // RadarGrid.tsx:19

        return out;
    }

    double RadarChart::axisAngle (int axis, int axes)
    {
        return 2.0 * rndPi * (double) axis / (double) std::max (1, axes) - rndPi / 2.0;   // polarUtils.ts:36-38
    }

    std::optional<juce::Point<float>> RadarChart::vertexIn (int series, int axis, juce::Point<float> c, float size) const
    {
        const auto& d = chartData();

        if (series < 0 || series >= d.seriesCount() || isHidden (series) || axis < 0 || axis >= d.rows())
            return std::nullopt;

        const auto& column = d.values[(size_t) series];

        if (axis >= (int) column.size() || ! column[(size_t) axis])
            return std::nullopt;

        const auto top = maxValue();
        const auto r = (float) (*column[(size_t) axis] / (top > 0.0 ? top : 1.0)) * size * maxShare;   // radialScale [0, max || 1]
        const auto a = axisAngle (axis, d.rows());
        return juce::Point<float> { c.x + r * (float) std::cos (a), c.y + r * (float) std::sin (a) };
    }

    std::optional<juce::Point<float>> RadarChart::vertex (int series, int axis) const  { return vertexIn (series, axis, centre(), chartSize()); }

    std::vector<std::vector<int>> RadarChart::runsOf (int series) const
    {
        const auto& d = chartData();
        const auto n = d.rows();
        std::vector<std::vector<int>> runs;

        if (series < 0 || series >= d.seriesCount() || n == 0)
            return runs;

        const auto& column = d.values[(size_t) series];
        const auto present = [&] (int axis) { return axis < (int) column.size() && column[(size_t) axis].has_value(); };
        int gap = -1;

        for (int i = 0; i < n && gap < 0; ++i)
            if (! present (i))
                gap = i;

        if (gap < 0)
        {
            std::vector<int> all;

            for (int i = 0; i < n; ++i)
                all.push_back (i);

            runs.push_back (std::move (all));
            return runs;
        }

        std::vector<int> run;

        for (int k = 1; k <= n; ++k)   // polarUtils.ts:48-66: runs start just after a missing axis
        {
            const auto axis = (gap + k) % n;

            if (present (axis))
            {
                run.push_back (axis);
                continue;
            }

            if (! run.empty())
                runs.push_back (std::move (run));

            run.clear();
        }

        if (! run.empty())
            runs.push_back (std::move (run));

        return runs;
    }

    float RadarChart::labelPadding() const
    {
        return std::min (16.0f, std::max (6.0f, 0.15f * chartSize() - frameLine));   // radarLabelLayout.ts:55-57
    }

    RadarChart::Anchor RadarChart::anchorFor (int axis) const
    {
        Anchor a;
        const auto n = chartData().rows();
        const auto angle = axisAngle (axis, n);
        const auto cosA = (float) std::cos (angle), sinA = (float) std::sin (angle);
        const auto r = maxRadius() + labelPadding();
        const auto c = centre();
        a.x = c.x + r * cosA;
        a.y = c.y + r * sinA;
        a.hAlign = std::abs (cosA) < 0.1f ? 0 : cosA > 0.0f ? 1 : -1;   // polarUtils.ts:40-45
        a.vAlign = sinA < -0.3f ? -1 : sinA > 0.3f ? 1 : 0;
        a.maxLines = std::abs (sinA) >= 0.7f ? 1 : 2;                    // radarLabelLayout.ts:83
        return a;
    }

    float RadarChart::labelBudget (int axis) const
    {
        const auto area = chartArea();
        const auto width = std::max (area.getWidth(), chartSize());
        const auto a = anchorFor (axis);
        const auto x = a.x - area.getX();
        const auto room = a.hAlign > 0 ? width - x - edgeMargin
                        : a.hAlign < 0 ? x - edgeMargin
                                       : 2.0f * (std::min (x, width - x) - edgeMargin);   // radarLabelLayout.ts:85-96
        return std::max (0.0f, room);
    }

    juce::StringArray RadarChart::labelLines (int axis) const
    {
        const auto& d = chartData();

        if (axis < 0 || axis >= d.rows())
            return {};

        const auto room = labelBudget (axis);

        if (room < minBudget)   // RadarAxisLabels.tsx:59
            return {};

        return rndWrap (d.categories[(size_t) axis], room, anchorFor (axis).maxLines, chartLabelFont());
    }

    void RadarChart::drawActiveDot (juce::Graphics& g, juce::Point<float> at, int series) const
    {
        const auto& k = theme::themeOf (*this);
        g.setColour (k.panel);
        g.fillEllipse (at.x - activeDotRadius, at.y - activeDotRadius, 2.0f * activeDotRadius, 2.0f * activeDotRadius);
        g.setColour (k.border);   // charts.css .openui-radar-chart-active-dot-outer: fill foreground (the surface, `panel`), stroke border-default 1 px
        g.drawEllipse (at.x - activeDotRadius, at.y - activeDotRadius, 2.0f * activeDotRadius, 2.0f * activeDotRadius, activeDotStroke);
        g.setColour (seriesColour (series));
        g.fillEllipse (at.x - activeDotInnerRadius, at.y - activeDotInnerRadius, 2.0f * activeDotInnerRadius, 2.0f * activeDotInnerRadius);
    }

    void RadarChart::paintPlot (juce::Graphics& g, juce::Rectangle<float>)
    {
        const auto& k = theme::themeOf (*this);
        const auto& d = chartData();
        const auto n = d.rows();
        const auto c = centre();
        const auto size = chartSize();
        const auto outer = size * maxShare;

        // grid: a polygon per level and a spoke per axis (RadarGrid.tsx:42-54)
        g.setColour (k.border);

        for (auto radius : ringRadii())
        {
            juce::Path ring;

            for (int i = 0; i < n; ++i)
            {
                const auto a = axisAngle (i, n);
                const juce::Point<float> p { c.x + radius * (float) std::cos (a), c.y + radius * (float) std::sin (a) };

                if (i == 0)
                    ring.startNewSubPath (p);
                else
                    ring.lineTo (p);
            }

            ring.closeSubPath();
            g.strokePath (ring, juce::PathStrokeType (1.0f));
        }

        for (int i = 0; i < n; ++i)
        {
            const auto a = axisAngle (i, n);
            g.drawLine (c.x, c.y, c.x + outer * (float) std::cos (a), c.y + outer * (float) std::sin (a), 1.0f);
        }

        // series: a closed outline when nothing is missing, else a polyline per run and a dot for a run of one (RadarSeries.tsx)
        for (auto s : visibleSeries())
        {
            for (const auto& run : runsOf (s))
            {
                std::vector<juce::Point<float>> points;

                for (auto axis : run)
                    if (const auto v = vertexIn (s, axis, c, size))
                        points.push_back (*v);

                if (points.size() == 1)
                {
                    drawMarker (g, points.front(), s, dotRadius, dotStroke);
                    continue;
                }

                juce::Path outline;

                for (size_t i = 0; i < points.size(); ++i)
                    if (i == 0)
                        outline.startNewSubPath (points[i]);
                    else
                        outline.lineTo (points[i]);

                if ((int) run.size() == n)
                    outline.closeSubPath();

                strokeSeries (g, outline, s, strokeWidth);

                if (! markIsPlain (s))
                    for (const auto& p : points)
                        drawMarker (g, p, s, dotRadius, dotStroke);   // high contrast: the mark on every vertex
            }
        }

        if (hoverTarget().valid())
            for (auto s : visibleSeries())
                if (const auto v = vertex (s, hoverTarget().index))
                    drawActiveDot (g, *v, s);

        // axis labels (RadarAxisLabels.tsx:70-87)
        g.setColour (theme::secondaryInkOf (*this));
        g.setFont (chartLabelFont());

        for (int axis = 0; axis < n; ++axis)
        {
            const auto lines = labelLines (axis);

            if (lines.isEmpty())
                continue;

            const auto a = anchorFor (axis);
            const auto height = (float) lines.size() * frameLine;
            const auto top = a.vAlign < 0 ? a.y - height : a.vAlign > 0 ? a.y : a.y - height / 2.0f;

            for (int i = 0; i < lines.size(); ++i)
            {
                const auto w = frameTextWidth (chartLabelFont(), lines[i]) + 2.0f;
                const auto left = a.hAlign > 0 ? a.x : a.hAlign < 0 ? a.x - w : a.x - w / 2.0f;
                g.drawText (lines[i], juce::Rectangle<float> (left, top + (float) i * frameLine, w, frameLine), juce::Justification::centredLeft, false);
            }
        }
    }

    HoverTarget RadarChart::targetAt (juce::Point<float> p, juce::Rectangle<float> plot) const
    {
        const auto n = chartData().rows();

        if (n == 0 || ! chartAreaIn (plot).contains (p))
            return {};

        const auto c = centre();
        auto angle = std::atan2 ((double) (p.y - c.y), (double) (p.x - c.x)) + rndPi / 2.0;   // RadarChart.tsx:60-66

        if (angle < 0.0)
            angle += 2.0 * rndPi;

        return { (int) std::lround (angle / (2.0 * rndPi / (double) n)) % n, -1 };
    }

    std::vector<TooltipItem> RadarChart::tooltipItems (HoverTarget t) const
    {
        std::vector<TooltipItem> out;
        const auto& d = chartData();

        if (t.index < 0 || t.index >= d.rows())
            return out;

        for (auto s : visibleSeries())
        {
            const auto& column = d.values[(size_t) s];
            const auto v = t.index < (int) column.size() ? column[(size_t) t.index] : std::nullopt;
            out.push_back ({ d.series[(size_t) s], tooltipValueText (v), s });
        }

        return out;
    }

}
