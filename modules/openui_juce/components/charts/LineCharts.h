#pragma once

#include "ChartFrame.h"
#include "Shapes.h"

// LineChart and AreaChart (Milestone 5, Track 1, task 1.4, MOO-949). Reference behaviour:
// docs/plans/research/m5-reference-behaviour.md sections 2 (LineChart) and 3 (AreaChart); rulings R-C17 and R-C18 in
// docs/plans/m5-rulings-charts.md. Both take their data from Series parts mounted (and hidden) in the `series` slot, as the
// bar charts do.
namespace openui::render::charts
{
    /** What Line and Area share: the point scale, the curve variant, the points of each visible series (a missing value
        breaks the line), the tooltip and the hover dots. Area stacks the visible series; Line does not. */
    class LineAreaFrame : public ChartFrame
    {
    public:
        static constexpr float strokeWidth = 2.0f;   // LineSeries.tsx, the area's edge line too
        static constexpr float dotRadius = 3.0f;     // dotRadius default, and a lone point's dot. radius-ok: a dot's size, not a corner
        static constexpr float activeDotRadius = 4.0f;        // the outer disc. radius-ok: a dot's size, not a corner
        static constexpr float activeDotInnerRadius = 2.0f;   // and the series-coloured dot in it. radius-ok: a dot's size, not a corner

        bool isStackedArea() const noexcept  { return area; }   // AreaChart.tsx:57, always stacked
        Curve curve() const noexcept         { return curveKind; }

        /** The points of series `series` as the next paint draws them, in component coordinates: one per category, x on the
            point scale, y at the series' value (an area's: the running total of the visible series below it). A missing
            value is `nullPoint()`. Empty for a hidden series. */
        std::vector<juce::Point<double>> pointsFor (int series) const;
        /** The line through those points with the chart's curve; a missing value starts a new subpath. */
        juce::Path edgePath (int series) const;
        /** The categories whose point has no defined neighbour: drawn as a dot. */
        std::vector<int> lonePointRows (int series) const;
        /** An area series' fill: one path, the whole stacked band through every row (a missing value adds 0), which paint clips to
            clipRuns. Empty for a line, and for an area with no run to draw. */
        std::vector<juce::Path> areaFills (int series) const;
        /** An area series' clip: the x ranges where it is drawn (AreaSeries.tsx:35-61). Natural and linear clip to each run of
            two or more present values; step extends each run to the midpoints between neighbours, so a lone point is a
            half-slot band either side. Empty for a line. */
        std::vector<std::pair<float, float>> clipRuns (int series) const;

        void update (const ComponentProps&, const RenderContext&) override;

    protected:
        explicit LineAreaFrame (bool areaChart);

        void paintPlot (juce::Graphics&, juce::Rectangle<float> plot) override;
        HoverTarget targetAt (juce::Point<float>, juce::Rectangle<float> plot) const override;
        std::vector<TooltipItem> tooltipItems (HoverTarget) const override;
        std::pair<double, double> valueExtent() const override;
        float categoryCentre (int index, juce::Rectangle<float> plot) const override;

    private:
        struct Level
        {
            std::optional<double> top;   ///< where the value is drawn; none when it is missing
            double base = 0.0;           ///< what the area is filled down to
        };

        /** The two scales of one paint or query, found once: the value extent behind the y scale is a walk over the data. */
        struct Scales
        {
            PointScale x;
            LinearScale y;
        };

        std::vector<int> loneRowsOf (const std::vector<juce::Point<double>>& points) const;
        // the helpers take the levels and scales already worked out, so a paint finds each once per series, not once per helper
        std::vector<std::pair<float, float>> runsIn (const std::vector<Level>& levels, const Scales&) const;
        juce::Path unbrokenEdge (const std::vector<Level>& levels, const Scales&) const;
        std::vector<juce::Point<double>> pointsIn (const std::vector<Level>& levels, const Scales&) const;
        std::vector<juce::Path> fillsIn (const std::vector<Level>& levels, const std::vector<std::pair<float, float>>& runs, const Scales&) const;
        Scales scalesFor (juce::Rectangle<float> plot) const;
        void drawActiveDot (juce::Graphics&, juce::Point<float> centre, int series) const;
        std::vector<Level> levelsFor (int series) const;
        PointScale xScale (juce::Rectangle<float> plot) const;

        const bool area;
        Curve curveKind = Curve::monotoneX;
    };

    class LineChart final : public LineAreaFrame
    {
    public:
        LineChart() : LineAreaFrame (false) {}
    };

    class AreaChart final : public LineAreaFrame
    {
    public:
        AreaChart() : LineAreaFrame (true) {}
    };

    /** d3.area(): the top edge left to right, then the base edge right to left, both through `curve`, closed. */
    juce::Path areaFillPath (const std::vector<juce::Point<double>>& top, const std::vector<juce::Point<double>>& base, Curve curve);

    /** Registers LineChart and AreaChart (Series is registered with the bar charts). */
    void registerLineCharts (ComponentRegistry&);
}
