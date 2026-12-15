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
        /** A chart in a composite card's body or footer: COMPOSITE_CARD_CHART_HEIGHT = 180 (react-ui CompositeCardBlock/index.tsx:33),
            applied to Area, Bar and Line with no location check (:59-62). m5-rulings.md Ruling 10. */
        static constexpr int compositeHeight = 180;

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
        /** How many times a legend was built (legendEntries) since construction: a paint builds it a few times, never once per mark. */
        int legendBuilds() const noexcept  { return legendBuildCount; }
        /** How many times the base layout (axes, plot, legend rectangle) was worked out since construction: once per width and state,
            not once per call. */
        int layoutRuns() const noexcept  { return layoutCount; }
        int getPreferredHeight (int width) override;

        //==============================================================================================================
        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void lookAndFeelChanged() override;
        void parentHierarchyChanged() override;
        /** Every chart has one slot of data parts (Series, ScatterSeries): mounted, then hidden, for they draw nothing. */
        void setSlotChildren (const juce::String&, const std::vector<juce::Component*>&) override;

    protected:
        /** For a chart whose hover key moves when its data does: put the hover back, or pass an invalid target to drop it. */
        void setHoverTarget (HoverTarget t) noexcept  { hover = t; }
        /** The marks, inside `plot` (component coordinates). */
        virtual void paintPlot (juce::Graphics&, juce::Rectangle<float> plot) = 0;
        /** What is under `p` (component coordinates); invalid when nothing is. Named apart from Component::hitTest. */
        virtual HoverTarget targetAt (juce::Point<float> p, juce::Rectangle<float> plot) const = 0;
        /** One row per visible series at `target`. */
        virtual std::vector<TooltipItem> tooltipItems (HoverTarget target) const = 0;
        /** Where the tooltip hangs for `target`: set, it sits centred above this point (floating-ui placement "top", offset 20,
            flipping below when there is no room); none, it follows the pointer at the right (placement "right-start"). */
        virtual std::optional<juce::Point<float>> tooltipAnchor (HoverTarget) const  { return std::nullopt; }
        /** The tooltip's heading: by default the category at `target.index`. */
        virtual juce::String tooltipTitle (HoverTarget target) const;
        /** The legend rows: by default one per series, by name. */
        virtual std::vector<LegendEntry> legendEntries() const;   // an override counts itself in legendBuildCount
        /** How many legend entries there are and what entry `i` is called, without building them: hidden-state and palette lookups
            run once per mark, and must not build the legend each time. They agree with legendEntries(). */
        virtual int legendCount() const;
        virtual juce::String legendName (int i) const;
        /** The series that are drawn (not hidden), as indexes into the data. */
        std::vector<int> visibleSeries() const;
        /** The y domain before nice(): by default the visible series' values (a hidden series rescales the axis, useChartData.ts:30-33),
            missing as 0, with 0 included when `includeZero` (research 0.3, utils/yDomain.ts). */
        virtual std::pair<double, double> valueExtent() const;
        /** Whether the legend entry called `name` is hidden. For legendEntries() overrides: isHidden asks legendEntries, so
            an override that needs the hidden state (the slice charts' percentages) must not call it. */
        void countLegendBuild() const noexcept  { ++legendBuildCount; }
        bool isHiddenName (const juce::String& name) const  { return hidden.count (name) > 0; }
        /** Drop every path, gradient, font or colour the subclass built from the theme (JIVE lesson 1). */
        virtual void dropThemeCaches() {}
        /** The data, the hidden set, a title or the card slot changed: drop what a subclass kept about them (not about the theme). */
        virtual void stateChanged() {}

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
        // `alpha` multiplies every colour a mark is drawn in (the reference's fill-opacity and stroke-opacity): a dimmed or faded mark,
        // whose marks do not overlap, needs no transparency layer, which is an offscreen image the size of the clip.
        void strokeSeries (juce::Graphics&, const juce::Path&, int series, float thickness, float alpha = 1.0f) const;
        void drawMarker (juce::Graphics&, juce::Point<float> centre, int series, float radius, float ringWidth = 1.0f, float alpha = 1.0f) const;
        /** `brightness` multiplies every channel of the series colour (the polar charts' hover filter); 1 leaves it as is. */
        void fillSeries (juce::Graphics&, const juce::Path& shape, int series, float brightness = 1.0f, float alpha = 1.0f) const;
        void paintSwatch (juce::Graphics&, juce::Rectangle<float> area, int series, float alpha = 1.0f) const;
        /** One grid line in the theme's border colour: dashed 3 on 3, or solid (a zero line when the domain spans negatives). */
        void paintGridLine (juce::Graphics&, juce::Line<float> line, bool solid) const;

        LegendStyle legendStyle = LegendStyle::row;
        bool cartesian = true;                 ///< false for Radar, Pie and Radial: no y axis, grid or x labels
        bool includeZero = true;               ///< the y domain includes 0 (Scatter opts out)
        bool compactInCompositeBody = false;   ///< Area, Bar and Line take compositeHeight in a composite body or footer
        bool legendToggles = true;             ///< a legend click hides the entry; the single stacked bar only highlights (SegmentedBar.tsx:28-29)
        bool legendSeparator = false;          ///< a 1 px rule, 12 px clear each side, between the chart and its row legend (SegmentedBar.tsx:228-240)
        bool paletteInOrder = false;           ///< colour i is chart[i % 11], not the distributed palette (SegmentedBar.tsx:65-68)

    private:
        struct Layout
        {
            juce::Rectangle<float> chart, plot, legend;
            float yAxisWidth = 0.0f;
            std::vector<double> ticks;
            LinearScale scale;
        };

        /** One drawn x label (CondensedXAxis.tsx): its full and drawn text, its hover box and the x its text is centred on. */
        struct XLabel
        {
            int index = -1;
            juce::String full, drawn;
            juce::Rectangle<float> box;
            float x = 0.0f;
        };

        /** The layout at `width`, kept until the data, the hidden set, a title, the height rules or the theme change. The reference is
            good until the next call that could change it: do not hold it across a call that asks for another width. */
        const Layout& layoutFor (int width) const;
        Layout buildLayout (int width) const;
        void invalidateLayout() noexcept  { layoutCache.valid = false; }
        int shownEntries() const;   ///< the legend entries that are not hidden
        int paletteSlot (int index) const;
        std::vector<XLabel> xLabelsFor (const Layout&) const;
        /** The hovered x label when its text is cut, so its tooltip shows the full text. */
        std::optional<XLabel> cutLabelHovered() const;
        /** The tooltip box for content `widest` by `height` px, placed at the hover point as the data tooltip is. */
        juce::Rectangle<int> placeTooltip (float widest, float height) const;
        int legendHeightFor (int width) const;
        std::vector<juce::Rectangle<int>> legendRects (juce::Rectangle<float> area, const std::vector<LegendEntry>& entries) const;
        int visibleStackedRows (int entryCount) const;
        bool stackedBeside (int width) const;

        void paintEmpty (juce::Graphics&);
        void paintAxes (juce::Graphics&, const Layout&);
        void paintXLabels (juce::Graphics&, const Layout&);
        void paintLegend (juce::Graphics&, const Layout&);
        void paintTooltip (juce::Graphics&);
        /** Runs `change`, then repaints and tells the parent when the preferred height moved. */
        template <typename Change>
        void changing (Change&& change);

        struct LayoutCache
        {
            bool valid = false;
            int width = 0;
            Layout layout;
        };

        ChartData data;
        mutable LayoutCache layoutCache;
        std::vector<juce::Component::SafePointer<juce::Component>> dataParts;
        std::set<juce::String> hidden;
        mutable int legendBuildCount = 0, layoutCount = 0;
        HoverTarget hover;
        int labelHover = -1;   // the category whose cut x label is under the pointer
        juce::Point<float> hoverPoint;
        int lastAskedWidth = -1, lastPreferredHeight = 0;   // so a theme change can tell when the height moved
        bool stackedExpanded = false;
        juce::String xTitle, yTitle;
        std::optional<int> requestedHeight;
        CardSlot cardSlot = CardSlot::none;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChartFrame)
    };
}
