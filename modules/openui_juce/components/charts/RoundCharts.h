#pragma once

#include "ChartFrame.h"
#include "Shapes.h"

// RadarChart, PieChart, RadialChart, SingleStackedBarChart and Slice (Milestone 5, Track 1, task 1.5, MOO-949). Reference
// behaviour: docs/plans/research/m5-reference-behaviour.md sections 4 (Radar), 7 (Pie), 8 (Radial), 9 (SingleStackedBar) and
// 10 (Slice), checked against the source under @openuidev/react-ui/src/components/Charts; rulings R-C19 and after in
// docs/plans/m5-rulings-charts.md. None of them has axes, so all four set `cartesian` false: the chart area is the base's
// chart rectangle (the plot it hands to paintPlot with its top 10 px put back).
namespace openui::render::charts
{
    /** labelWrap.ts wrapLabelLines, for the radar axis labels: whitespace breaks, a word wider than `room` cut at the longest prefix
        that fits (at least one character), the last of `maxLines` ending in an ellipsis. Declared here so a test can pin the cut. */
    juce::StringArray rndWrap (const juce::String& text, float room, int maxLines, const juce::Font& font);

    /** What the polar charts share with the single bar: one row per slice (a label and a value), the stacked or row legend
        text and the one-row tooltip. The rows come from `labels` and `values`, or, when `values` is empty, from Slice elements
        in `labels` (the library schema types `labels` as strings, so that form only arrives from a host that skips the check). */
    struct SliceRow
    {
        juce::String label;
        std::optional<double> raw;   ///< none: no data (a Slice whose value is not a number)
        double value = 0.0;          ///< raw, or 0
    };

    class SliceFrame : public ChartFrame
    {
    public:
        /** The rows as drawn: largest first for the pie and the radial chart (utils/polarUtils.ts sortByValueDescending, stable),
            as written for the single bar. */
        const std::vector<SliceRow>& slices() const noexcept  { return rows; }
        /** The entries the legend has not hidden, in drawn order. */
        std::vector<int> visibleSlices() const;
        /** The sum of the visible entries' values, a missing one excluded: what percentages are taken of (R-C19). */
        double visibleTotal() const;
        /** The legend's right-hand text for `entry`: "No data", or its share of visibleTotal to one decimal ("0.0%" when the
            total is 0), as shared/core/StackedLegend formatStackedValue does. */
        juce::String legendValue (int entry) const;
        /** How many times the visible totals were summed since construction: the legend finds them once, a paint or hit test a few
            times, never once per slice (an O(n) sum per slice is O(n squared) at 50 slices). */
        int totalsBuilds() const noexcept  { return totalsCount; }

        void update (const ComponentProps&, const RenderContext&) override;

    protected:
        explicit SliceFrame (bool sortDescending);

        std::vector<LegendEntry> legendEntries() const override;
        int legendCount() const override  { return (int) rows.size(); }
        juce::String legendName (int i) const override  { return i >= 0 && i < (int) rows.size() ? rows[(size_t) i].label : juce::String(); }
        std::vector<TooltipItem> tooltipItems (HoverTarget) const override;
        juce::String tooltipTitle (HoverTarget) const override;

        /** The chart's own rectangle (the base trims its top 10 px for a cartesian plot). */
        static juce::Rectangle<float> chartRectOf (juce::Rectangle<float> plot)  { return plot.withTop (plot.getY() - 10.0f); }

    private:
        /** The two totals the legend takes percentages of: the visible values with a negative one counted as 0 (the single bar), and
            the raw sum (the pie and the radial chart, which show a negative share). Found once per legend, not once per row. */
        struct Totals { double clamped = 0.0, raw = 0.0; };
        Totals totals() const;
        juce::String legendValueIn (int entry, const Totals&) const;
        void readRows (const juce::var& labels, const juce::var& values);

        const bool sorted;
        std::vector<SliceRow> rows;
        mutable int totalsCount = 0;
    };

    //==================================================================================================================
    class PieChart final : public SliceFrame
    {
    public:
        static constexpr float outerShare = 0.45f;        // PieChart.tsx:97, of the chart size
        static constexpr float donutBandInner = 0.9f;     // DONUT_BAND_INNER, PieChart.tsx:23: the band starts here, of the outer radius
        static constexpr float donutHole = 0.28f;         // DONUT_HOLE, PieChart.tsx:25: of the band's inner radius
        static constexpr double donutPadDegrees = 0.5;    // DONUT_PADDING_ANGLE, PieChart.tsx:27
        static constexpr float hoverLift = 8.0f;          // PIE_HOVER_OFFSET, PieSlices.tsx:12
        static constexpr float dimmedOpacity = 0.4f;      // polarUtils.ts getSliceStyle

        PieChart();

        struct Geometry
        {
            juce::Point<float> centre;
            float size = 0.0f, outer = 0.0f, inner = 0.0f, hole = 0.0f;
        };

        bool isDonut() const noexcept          { return donut; }
        bool isSemiCircular() const noexcept   { return semi; }
        /** The chart's size and radii as the next paint draws them, in component coordinates. */
        Geometry geometry() const;
        /** The wedge of entry `entry` before any hover lift: empty when the entry is hidden. */
        juce::Path slicePath (int entry) const;
        /** The donut's track under the wedge (hole to the band's inner radius); empty for a pie. */
        juce::Path trackPath (int entry) const;
        /** What the pointer hits: the wedge, or for a donut the whole slice from the hole out. */
        juce::Path hitPath (int entry) const;
        /** How far the wedge is lifted now: 8 px along its bisector when it is the hovered one, else none. */
        juce::Point<float> liftOf (int entry) const;
        float opacityOf (int entry) const;   ///< 1, or 0.4 for every slice but the hovered one while one is hovered

        void update (const ComponentProps&, const RenderContext&) override;

    protected:
        void paintPlot (juce::Graphics&, juce::Rectangle<float> plot) override;
        HoverTarget targetAt (juce::Point<float>, juce::Rectangle<float> plot) const override;

    private:
        struct Wedge { int entry = -1; ArcSpec band, track, hit; };

        Geometry geometryIn (juce::Rectangle<float> chart) const;
        std::vector<Wedge> wedgesFor (const Geometry&) const;
        juce::Path pathAt (const ArcSpec&, const Geometry&) const;

        bool donut = false, semi = false;
    };

    //==================================================================================================================
    class RadialChart final : public SliceFrame
    {
    public:
        static constexpr float maxShare = 0.45f;       // RadialChart.tsx:86, of the chart size
        static constexpr float minShare = 0.25f;       // RadialChart.tsx:87, of the max radius
        static constexpr float barGap = 2.0f;          // BAR_GAP, RadialChart.tsx:19
        static constexpr float cornerRadius = 10.0f;   // RadialChart.tsx:51. radius-ok: a radial bar's rounded end, a data mark
        static constexpr float dimmedOpacity = 0.4f;

        RadialChart();

        struct Geometry
        {
            juce::Point<float> centre;
            float size = 0.0f, maxRadius = 0.0f, minRadius = 0.0f, thickness = 0.0f;
        };

        Geometry geometry() const;
        /** The bar of entry `entry` (an arc from 12 o'clock, clockwise, value / the largest visible value of a turn): empty for a hidden entry. */
        juce::Path barPath (int entry) const;
        float opacityOf (int entry) const;

    protected:
        void paintPlot (juce::Graphics&, juce::Rectangle<float> plot) override;
        HoverTarget targetAt (juce::Point<float>, juce::Rectangle<float> plot) const override;

    private:
        /** What every bar reads: the visible entries in order and the largest of their values. Found once per paint or hit test. */
        struct Bars
        {
            std::vector<int> shown;
            double maxValue = 0.0;
        };

        Geometry geometryIn (juce::Rectangle<float> chart) const;
        Bars barsNow() const;
        juce::Path barIn (int entry, const Geometry&, const Bars&) const;
    };

    //==================================================================================================================
    class SingleStackedBarChart final : public SliceFrame
    {
    public:
        // dist/components/Charts/SegmentedBar/segmentedBar.css:1 (one minified line): .openui-segmented-bar height 20px, padding
        // --openui-space-2xs (4px), gap --openui-space-3xs (2px); .openui-segmented-bar-segment min-width 2px;
        // .openui-segmented-bar-segment-line height 1px, left 5px, width calc(100% - 10px), centred.
        static constexpr float trackHeight = 20.0f;
        static constexpr float padding = 4.0f, gap = 2.0f;
        static constexpr float minSegmentWidth = 2.0f;
        static constexpr float lineHeight = 1.0f, lineInset = 5.0f;
        static constexpr float lineAlphaLight = 0.3f;   // --openui-border-accent-emphasis alpha in the light tokens
        static constexpr float lineAlphaDark = 0.4f;    // and in the dark tokens (dist/styles/index.css)
        static constexpr float dimmedOpacity = 0.5f;     // SegmentedBar.tsx:195

        SingleStackedBarChart();

        /** The bar's track: the full width, 20 px tall. */
        juce::Rectangle<float> trackBounds() const;
        /** Segment `entry`'s rectangle: inside the 4 px padding (so 12 px tall), its share of the width left after the 2 px gaps
            between the segments that have data, at least 2 px; empty for no data. */
        juce::Rectangle<float> segmentBounds (int entry) const;
        /** The 1 px line across segment `entry`'s middle, 5 px in from each side (at least 2 px long); empty for no data. */
        juce::Rectangle<float> segmentLineBounds (int entry) const;
        float opacityOf (int entry) const;   ///< 1, or 0.5 for every segment but the hovered one while one is hovered
        /** "{value}" then "{percentage}%" as the tooltip's Value and Percentage rows read. */
        juce::String percentageText (int entry) const;
        /** How many times the flex freeze loop has run for this chart: once per layout, not once per paint, hit test or tooltip. */
        int layoutRuns() const noexcept  { return layoutCount; }

        void update (const ComponentProps&, const RenderContext&) override;
        void resized() override;

    protected:
        void paintPlot (juce::Graphics&, juce::Rectangle<float> plot) override;
        HoverTarget targetAt (juce::Point<float>, juce::Rectangle<float> plot) const override;
        std::vector<TooltipItem> tooltipItems (HoverTarget) const override;
        std::optional<juce::Point<float>> tooltipAnchor (HoverTarget) const override;   // the segment's top centre
        void dropThemeCaches() override;

    private:
        /** Every segment's rectangle, one per slice (empty for no data), found once per layout. A layout is the track width and the visible
            total; the data, a size change and a theme change drop it too. */
        struct SegmentLayout
        {
            bool valid = false;
            float width = 0.0f;
            std::vector<juce::Rectangle<float>> boxes;
            std::vector<juce::Path> fills;     ///< each segment's outline, rounded on the outer corners of the first and last only
            std::vector<juce::Path> shadows;   ///< the same outlines shrunk by the resting shadow's spread, what the shadow is cast from
            int first = -1, last = -1;         ///< the first and last segment with data
        };

        const SegmentLayout& segmentLayout() const;
        void stateChanged() override  { layout.valid = false; }

        mutable SegmentLayout layout;
        mutable int layoutCount = 0;
    };

    //==================================================================================================================
    class RadarChart final : public ChartFrame
    {
    public:
        static constexpr float maxShare = 0.35f;       // useRadarChartOrchestrator.ts:91, of the chart size
        static constexpr int rings = 5;                // gridLevels, RadarChart.tsx
        static constexpr float minBudget = 12.0f;      // MIN_RADAR_LABEL_BUDGET: a label with less room is not drawn
        static constexpr float edgeMargin = 4.0f;      // EDGE_MARGIN
        static constexpr float strokeWidth = 2.0f;
        static constexpr float dotRadius = 4.0f;       // dotRadius default: a lone present vertex. radius-ok: a dot's size, not a corner
        static constexpr float activeDotRadius = 4.0f, activeDotInnerRadius = 2.0f;   // radius-ok: dot sizes, not corners
        static constexpr float activeDotStroke = 1.0f; // .openui-radar-chart-active-dot-outer stroke-width
        static constexpr float dotStroke = 1.5f;       // .openui-radar-chart-dot stroke-width

        RadarChart();

        float chartSize() const;                       ///< max (150, min (500, width, chart height))
        juce::Point<float> centre() const;
        float maxRadius() const;                       ///< 0.35 of the size
        double maxValue() const;                       ///< the largest visible value, 0 when none is above 0 (the scale then runs over 1)
        std::vector<float> ringRadii() const;          ///< (i + 1) / 5 of maxRadius
        /** 2 pi i / n minus a quarter turn: axis 0 points up, then clockwise. */
        static double axisAngle (int axis, int axes);
        /** Series `series`' vertex on axis `axis`, in component coordinates; none for a missing value or a hidden series. */
        std::optional<juce::Point<float>> vertex (int series, int axis) const;
        /** The runs a series is drawn in: every axis as one closed run when none is missing, else the runs of present vertices,
            each starting just after a missing axis (polarUtils.ts radarPresentRuns). Entries are axis numbers. */
        std::vector<std::vector<int>> runsOf (int series) const;
        /** The padding between the outer ring and a label: min (16, max (6, 0.15 size - 15)). */
        float labelPadding() const;
        /** The lines axis `axis`' label is drawn in; empty when the room beside it is under 12 px (the label is hidden). */
        juce::StringArray labelLines (int axis) const;
        /** The room beside the label of axis `axis`, along its alignment (radarLabelLayout.ts:85-96). */
        float labelBudget (int axis) const;

        void update (const ComponentProps&, const RenderContext&) override;

    protected:
        void paintPlot (juce::Graphics&, juce::Rectangle<float> plot) override;
        HoverTarget targetAt (juce::Point<float>, juce::Rectangle<float> plot) const override;
        std::vector<TooltipItem> tooltipItems (HoverTarget) const override;

    private:
        struct Anchor { float x = 0, y = 0; int hAlign = 0, vAlign = 0, maxLines = 1; };   // hAlign: -1 end, 0 middle, 1 start; vAlign: -1 bottom, 0 middle, 1 top

        juce::Rectangle<float> chartArea() const;
        juce::Rectangle<float> chartAreaIn (juce::Rectangle<float> plot) const;
        Anchor anchorFor (int axis) const;
        std::optional<juce::Point<float>> vertexIn (int series, int axis, juce::Point<float> centre, float size, double top) const;
        void drawActiveDot (juce::Graphics&, juce::Point<float>, int series) const;
    };

    /** Registers RadarChart, PieChart, RadialChart, SingleStackedBarChart and Slice. */
    void registerRoundCharts (ComponentRegistry&);
}
