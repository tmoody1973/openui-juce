#pragma once

#include "ChartFrame.h"

// BarChart, HorizontalBarChart and the Series part (Milestone 5, Track 1, task 1.3, MOO-949). Reference behaviour:
// docs/plans/research/m5-reference-behaviour.md sections 1 (BarChart), 5 (HorizontalBarChart) and 6 (Series).
namespace openui::render::charts
{
    /** One drawn bar (or stacked segment), in component coordinates. `value` is the series' own value (a missing one is
        0); `rounded` is true when the end away from the zero line carries the corner radius. */
    struct BarMark
    {
        int row = 0, series = 0;
        juce::Rectangle<float> rect;
        double value = 0.0;
        bool rounded = false;
    };

    /** What the vertical and the horizontal chart share: the grouped or stacked variant, the value extent over every
        series, the tooltip, the mark painter, and the hidden Series parts mounted in the `series` slot. */
    class BarFrame : public ChartFrame
    {
    public:
        static constexpr float maxBarWidth = 16.0f;        // DEFAULT_MAX_BAR_WIDTH
        static constexpr float barRadius = 4.0f;           // BAR_RADIUS. radius-ok: a data mark's rounded end, not a control corner
        static constexpr float lineInset = 6.0f;           // LINE_PADDING
        static constexpr float lineMinLength = 8.0f;       // MIN_LINE_DIMENSION
        static constexpr float lineMinThickness = 3.0f;    // a vertical bar needs this width for its line
        static constexpr float hoverAlpha = 0.04f;         // the hover highlight's opacity

        bool isStacked() const noexcept  { return stacked; }

        /** The marks of the visible series as the next paint draws them: row by row, series in order. */
        std::vector<BarMark> barMarks() const  { return marksIn (plotBounds()); }

        void update (const ComponentProps&, const RenderContext&) override;

    protected:
        explicit BarFrame (bool horizontalBars);

        virtual std::vector<BarMark> marksIn (juce::Rectangle<float> plot) const = 0;
        /** The rectangle the hover highlight covers for category `row`. */
        virtual juce::Rectangle<float> highlightFor (int row, juce::Rectangle<float> plot) const = 0;

        std::pair<double, double> valueExtent() const override;
        std::vector<TooltipItem> tooltipItems (HoverTarget) const override;

        /** The segments of row `row` for the visible series, in value space: grouped bars run from 0 to the value; stacked
            ones from the running total of their sign. Only the outermost non-zero segment of each sign is `rounded`. */
        struct Segment
        {
            int series = 0;
            double from = 0.0, to = 0.0;
            bool rounded = false;
        };
        std::vector<Segment> segmentsFor (int row) const;

        /** The highlight under the marks, then the marks with their internal lines. */
        void paintBars (juce::Graphics&, juce::Rectangle<float> plot) const;

        const bool horizontal;

    private:
        bool stacked = false;
    };

    class BarChart final : public BarFrame
    {
    public:
        BarChart();

    protected:
        std::vector<BarMark> marksIn (juce::Rectangle<float> plot) const override;
        juce::Rectangle<float> highlightFor (int row, juce::Rectangle<float> plot) const override;
        void paintPlot (juce::Graphics&, juce::Rectangle<float> plot) override;
        HoverTarget targetAt (juce::Point<float>, juce::Rectangle<float> plot) const override;
    };

    /** Rows of label over bar (horizontalBarGeometry.ts). The body scrolls by the mouse wheel when the rows are taller than
        it; the value axis is the fixed 40 px band under the body. */
    class HorizontalBarChart final : public BarFrame
    {
    public:
        static constexpr float barHeight = 16.0f, barGap = 10.0f, groupPadding = 16.0f, singleRowMin = 80.0f;
        static constexpr float axisBandHeight = 40.0f, bodyPad = 10.0f, axisInset = 16.0f;

        HorizontalBarChart();

        void update (const ComponentProps&, const RenderContext&) override;
        void resized() override;

        /** The body, the axis band and the rows' geometry for `plot` as paintPlot receives it. */
        struct Rows
        {
            juce::Rectangle<float> body, axis;
            float groupHeight = 0.0f, contentHeight = 0.0f, topPad = 0.0f, maxScroll = 0.0f;
        };
        Rows rowsFor (juce::Rectangle<float> plot) const;
        Rows rows() const  { return rowsFor (plotBounds()); }

        float scrollOffset() const;                 ///< the offset in force: clamped to what the data allows now
        void scrollBy (float pixels);               ///< snaps to the nearest whole row
        void scrollRows (int rows);                 ///< steps whole rows from the boundary the offset is on or between; clamped
        static constexpr float wheelThreshold = 0.5f;   ///< smooth wheel units that make one row step (R-C16)
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    protected:
        std::vector<BarMark> marksIn (juce::Rectangle<float> plot) const override;
        juce::Rectangle<float> highlightFor (int row, juce::Rectangle<float> plot) const override;
        void paintPlot (juce::Graphics&, juce::Rectangle<float> plot) override;
        HoverTarget targetAt (juce::Point<float>, juce::Rectangle<float> plot) const override;

    private:
        float rowTop (int row, const Rows&) const;
        LinearScale valueScale (juce::Rectangle<float> plot) const;

        /** The category labels cut to the plot width: measuring text is the dear part of a paint, and neither the width nor the
            labels change between two frames of a hover or a scroll. Kept until the width, the labels or the theme change. */
        const std::vector<juce::String>& truncatedLabels (float width, const juce::Font&) const;
        void dropThemeCaches() override  { labelCache.valid = false; }

        struct LabelCache
        {
            bool valid = false;
            float width = 0.0f;
            std::vector<juce::String> source, cut;
        };

        mutable LabelCache labelCache;
        float scroll = 0.0f, wheelAccum = 0.0f;
        juce::String xTitleText, yTitleText;
    };

    /** Registers BarChart, HorizontalBarChart and Series. */
    void registerBarCharts (ComponentRegistry&);
}
