#pragma once

#include <set>
#include <utility>

#include "ChartCore.h"
#include "Scales.h"

// The painted base every chart in the family subclasses (Milestone 5, Track 1, task 1.2). It owns what the reference
// shares between charts (research 0.1 to 0.5): the y axis and dashed grid, the x labels, the legend (row or stacked), the
// hidden-series set, the hover state and the tooltip, the empty state and the height rules. A subclass paints its marks
// in paintPlot and answers targetAt and tooltipItems; everything it reads from the theme it reads in paint, and anything
// it caches from the theme it drops in dropThemeCaches.
namespace openui::render::charts
{
    /** What the pointer is over: a category (row) and, for charts whose marks are per series, the series. */
    struct HoverTarget
    {
        int index = -1;
        int series = -1;

        bool valid() const noexcept  { return index >= 0; }
    };

    /** One tooltip row: the swatch of legend entry `series`, its name and the formatted value. */
    struct TooltipItem
    {
        juce::String name, value;
        int series = -1;
    };

    /** One legend row. `value` is the stacked legend's right-hand text (empty in the row legend). */
    struct LegendEntry
    {
        juce::String name, value;
    };

    class ChartFrame : public RenderedComponent
    {
    public:
        enum class LegendStyle { none, row, stacked };

        static constexpr int defaultHeight = 296;       // Charts/utils/constants.ts DEFAULT_CHART_HEIGHT
        static constexpr int compositeBodyHeight = 180; // a chart in a composite card body (m5-rulings.md Ruling 10)

        ChartFrame();
        ~ChartFrame() override;

        //==============================================================================================================
        /** New data in place (a re-parse or a streamed value): the hidden series and the hover survive; a hover past the
            last row is dropped. */
        void setData (ChartData);
        const ChartData& chartData() const noexcept  { return data; }

        /** Legend click: hide or show entry `entry`. Refused (false, nothing changes) when it is the last one shown. */
        bool toggleSeries (int entry);
        bool isHidden (int entry) const;
        bool isVisibleSeries (int entry) const  { return ! isHidden (entry); }

        /** The pointer at `p` (local coordinates): what a mouse move does. */
        void hoverAt (juce::Point<float> p);
        void clearHover();
        HoverTarget hoverTarget() const noexcept  { return hover; }

        /** What a click at `p` does: toggles the legend entry under it, or the stacked legend's "Show more". */
        void handleClick (juce::Point<float> p);

        //==============================================================================================================
        // Geometry, as the next paint draws it (for subclasses, tests and hit-testing).
        juce::Rectangle<float> plotBounds() const;
        std::vector<double> yTicks() const;
        bool showsEmptyState() const noexcept  { return data.empty(); }
        juce::Rectangle<int> legendEntryBounds (int entry) const;   ///< empty when the entry is not shown
        juce::Rectangle<int> showMoreBounds() const;                ///< the stacked legend's "Show more" row, or empty
        juce::Rectangle<int> tooltipBounds() const;                 ///< empty when no tooltip is shown
        std::vector<juce::String> tooltipText() const;              ///< title, rows ("name value") and any "Click to view all"

        /** The colour and mark entry `index` is painted with now: the theme's chart palette and seriesMarks at
            paletteIndices (entry count)[index]. Read from the theme in force, never cached. */
        juce::Colour seriesColour (int index) const;
        const theme::SeriesMark& seriesMark (int index) const;
        /** The reference's look: a solid line and a round dot. False for every mark high contrast adds. */
        bool markIsPlain (int index) const;

        int chartHeight() const;
        int getPreferredHeight (int width) override;

        //==============================================================================================================
        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void lookAndFeelChanged() override;
        void parentHierarchyChanged() override;

    protected:
        /** The marks, inside `plot` (component coordinates). */
        virtual void paintPlot (juce::Graphics&, juce::Rectangle<float> plot) = 0;
        /** What is under `p` (component coordinates); invalid when nothing is. Named apart from Component::hitTest. */
        virtual HoverTarget targetAt (juce::Point<float> p, juce::Rectangle<float> plot) const = 0;
        /** One row per visible series at `target`. */
        virtual std::vector<TooltipItem> tooltipItems (HoverTarget target) const = 0;
        /** The tooltip's heading: by default the category at `target.index`. */
        virtual juce::String tooltipTitle (HoverTarget target) const;
        /** The legend rows: by default one per series, by name. */
        virtual std::vector<LegendEntry> legendEntries() const;
        /** The y domain before nice(): by default every series' values (hidden ones too, so toggling does not rescale),
            missing as 0, with 0 included when `includeZero` (research 0.3, utils/yDomain.ts). */
        virtual std::pair<double, double> valueExtent() const;
        /** Drop every path, gradient, font or colour the subclass built from the theme (JIVE lesson 1). */
        virtual void dropThemeCaches() {}

        /** The cartesian wrappers' shared props: labels, series, xLabel, yLabel, height, and the card slot's height. */
        void applyCartesianProps (const ComponentProps&, const RenderContext&);
        void setAxisTitles (const juce::String& xTitle, const juce::String& yTitle);
        void setRequestedHeight (std::optional<int> height);
        void setCardSlot (CardSlot slot);

        /** The y scale for `plot`: domain from valueExtent, nice()d, range bottom to top. */
        LinearScale yScale (juce::Rectangle<float> plot) const;
        /** The width of one category and the centre of category `index` across `plot`. */
        float slotWidth (juce::Rectangle<float> plot) const;
        virtual float categoryCentre (int index, juce::Rectangle<float> plot) const;

        // Series marks (brief: every chart strokes and marks series i with seriesMarks[paletteIndices[i]]).
        void strokeSeries (juce::Graphics&, const juce::Path&, int series, float thickness) const;
        void drawMarker (juce::Graphics&, juce::Point<float> centre, int series, float radius) const;
        void fillSeries (juce::Graphics&, const juce::Path& shape, int series) const;
        void paintSwatch (juce::Graphics&, juce::Rectangle<float> area, int series) const;

        LegendStyle legendStyle = LegendStyle::row;
        bool cartesian = true;                 ///< false for Radar, Pie and Radial: no y axis, grid or x labels
        bool includeZero = true;               ///< the y domain includes 0 (Scatter opts out)
        bool compactInCompositeBody = false;   ///< Area, Bar and Line take compositeBodyHeight in a composite body

    private:
        struct Layout
        {
            juce::Rectangle<float> chart, plot, legend;
            float yAxisWidth = 0.0f;
            std::vector<double> ticks;
            LinearScale scale;
        };

        Layout layoutFor (int width) const;
        int legendHeightFor (int width) const;
        std::vector<juce::Rectangle<int>> legendRects (juce::Rectangle<float> area) const;
        int visibleStackedRows() const;
        bool stackedBeside (int width) const;

        void paintEmpty (juce::Graphics&);
        void paintAxes (juce::Graphics&, const Layout&);
        void paintXLabels (juce::Graphics&, const Layout&);
        void paintLegend (juce::Graphics&, const Layout&);
        void paintTooltip (juce::Graphics&);
        /** Runs `change`, then repaints and tells the parent when the preferred height moved. */
        template <typename Change>
        void changing (Change&& change);

        ChartData data;
        std::set<juce::String> hidden;
        HoverTarget hover;
        juce::Point<float> hoverPoint;
        bool stackedExpanded = false;
        juce::String xTitle, yTitle;
        std::optional<int> requestedHeight;
        CardSlot cardSlot = CardSlot::none;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChartFrame)
    };
}
