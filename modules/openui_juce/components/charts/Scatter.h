#pragma once

#include "ChartFrame.h"

// ScatterChart, ScatterSeries and Point (Milestone 5, Track 1, task 1.6, MOO-949). Reference: @openuidev/react-ui
// src/components/Charts/ScatterChart and hooks/cartesian/useScatterChartOrchestrator.ts; rulings R-C26 onwards in
// docs/plans/m5-rulings-charts.md. The chart has numeric x and y axes of its own, so it sets `cartesian` false and paints
// its axes, grid and titles itself; the base supplies the legend, hover state, tooltip and empty state.
namespace openui::render::charts
{
    class ScatterChart final : public ChartFrame
    {
    public:
        static constexpr float dotRadius = 4.0f;        // ScatterChart.tsx default dotRadius. radius-ok: a dot's size, not a corner
        static constexpr float hoverScale = 1.5f;       // ScatterDots.tsx:20 hovered dot radius x 1.5
        static constexpr float dimmedOpacity = 0.3f;    // ScatterDots.tsx: other datasets while a dot is hovered
        static constexpr float snapRadius = 30.0f;      // useScatterChartOrchestrator.ts:16 SNAP_RADIUS. radius-ok: a hit distance, not a corner
        static constexpr float xAxisHeight = 28.0f;     // useScatterChartOrchestrator.ts:17 X_AXIS_HEIGHT
        static constexpr float ringWidth = 1.5f;        // charts.css .openui-scatter-chart-dot stroke-width
        static constexpr int minTickSpacing = 60;       // NumericXAxis.tsx and VerticalGrid.tsx MIN_TICK_SPACING

        struct Point
        {
            double x = 0.0, y = 0.0;
            int sourceIndex = 0;   ///< position in the written points (a dropped point leaves a gap)
        };

        struct Dataset
        {
            juce::String name;
            std::vector<Point> points;   ///< only points whose x and y are both numbers
        };

        /** The axes as the next paint draws them, in component coordinates. */
        struct Geometry
        {
            juce::Rectangle<float> plot;   ///< the area the dots are in (the reference's plot group)
            LinearScale x, y;              ///< niced; range in plot-local pixels
            float yAxisWidth = 0.0f;
            std::vector<double> xTicks, yTicks;
        };

        ScatterChart();

        void update (const ComponentProps&, const RenderContext&) override;

        const std::vector<Dataset>& datasets() const noexcept  { return sets; }
        Geometry geometry() const;
        /** The centre of point `point` of dataset `set`, in component coordinates. */
        juce::Point<float> dotCentre (int set, int point) const;
        /** The centre of a point inside geometry `g` already built: the paint and hit-test loops build the geometry once. */
        static juce::Point<float> dotCentreIn (const Geometry& g, const Point& p);
        /** How many times the axes were worked out since construction; a paint or a hit test must cost one, not one per dot. */
        int geometryRuns() const noexcept  { return geometryCount; }
        /** The radius it is drawn with now: 4, or 6 when it is the hovered dot. */
        float radiusOf (int set, int point) const;
        /** The one place the dot radius is decided: paint and hover both ask it. */
        static float radiusFor (bool hovered);
        /** The opacity dataset `set` is drawn with: 0.3 while a dot of another dataset is hovered, else 1. */
        float opacityOf (int set) const;
        /** The hover target is (flat index over every dataset's points, dataset); these give the pair back. */
        std::pair<int, int> pointOf (HoverTarget) const;

    protected:
        void paintPlot (juce::Graphics&, juce::Rectangle<float> plot) override;
        HoverTarget targetAt (juce::Point<float>, juce::Rectangle<float> plot) const override;
        std::vector<TooltipItem> tooltipItems (HoverTarget) const override;
        juce::String tooltipTitle (HoverTarget) const override;
        std::vector<LegendEntry> legendEntries() const override;

    private:
        Geometry geometryIn (juce::Rectangle<float> plot) const;
        int flatIndex (int set, int point) const;

        std::vector<Dataset> sets;
        mutable int geometryCount = 0;
        std::optional<juce::String> xLabel, yLabel;   ///< none: the tooltip rows read "X" and "Y"
    };

    void registerScatterCharts (ComponentRegistry&);
}
