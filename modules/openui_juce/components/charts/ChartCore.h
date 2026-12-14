#pragma once

#include <optional>
#include <vector>

#include "../Standard.h"

// The chart family's pure functions (Milestone 5, Track 1, task 1.2): value coercion, the data shaping every cartesian
// wrapper shares, the palette distribution, number formats and the axis label plans. Reference behaviour is
// docs/plans/research/m5-reference-behaviour.md sections 0.1 to 0.5 and 1.1; each function cites the reference file.
namespace openui::render::charts
{
    /** Charts/utils/chartValue.ts toChartNumber: a finite number, a numeric string (trimmed, ECMA StringToNumber) or a
        boolean (1 / 0); null for anything else, including NaN, the infinities and an empty or blank string. */
    std::optional<double> toChartNumber (const juce::var&);

    /** genui-lib/helpers.ts asArray: an array as is, null (void or undefined) as [], anything else wrapped. */
    juce::Array<juce::var> asArray (const juce::var&);

    /** One `Series` element's props: `category` names the series, `values` holds one raw value per label. */
    struct SeriesInput
    {
        juce::String category;
        juce::Array<juce::var> values;
    };

    /** The shaped rows of a cartesian chart. `values[s][row]` is series `s` at category `row`; nullopt is a missing value
        (a short `values` array, null, or anything toChartNumber rejects). Series are in first-seen order, which is also the
        order their colours are given out in (Charts/utils/dataUtils.ts getDataKeys). */
    struct ChartData
    {
        std::vector<juce::String> categories;
        std::vector<juce::String> series;
        std::vector<std::vector<std::optional<double>>> values;

        int rows() const noexcept         { return (int) categories.size(); }
        int seriesCount() const noexcept  { return (int) series.size(); }
        bool empty() const noexcept       { return categories.empty(); }
    };

    /** genui-lib/helpers.ts buildChartData, the `labels` plus `Series` form: one row per label; series `s` gets a value at
        row `i` only when `i < values.size()`. A later series with the same category overwrites the rows it covers. */
    ChartData buildChartData (const juce::var& labels, const std::vector<SeriesInput>&);

    /** The same, from the props as evaluated: `series` either a list of Series elements (any component value whose
        `category` is a string and `values` a list) or, when its first item is itself a list, the tabular form, where
        column 0 of each row is the category and `labels[1..]` name the series. */
    ChartData buildChartData (const juce::var& labels, const juce::var& series);

    /** Charts/utils/paletteUtils.ts getDistributedColors over the 11-colour palette: which palette index series `i` of
        `seriesCount` takes. 1 gives {5}; 2 gives {4, 6}; 3 or more `wrap (5 + i - floor ((n - 1) / 2))`. */
    std::vector<int> paletteIndices (int seriesCount);
    /** paletteIndices (n)[i] without building the list: -1 for an i outside 0 to n - 1. */
    int paletteIndexAt (int i, int n);

    /** Charts/utils/styleUtils.ts numberTickFormatter: K, M, B, T from 1e3, 1e6, 1e9, 1e12 with one decimal while the
        scaled value is below 10 (JavaScript toFixed rounding); below 1000 a non-integer shows two decimals. */
    juce::String formatTick (double);

    /** shared/core/PortalTooltip/utils tooltipNumberFormatter: below 100000 in magnitude en-US grouping with at most three
        decimals (toLocaleString), else K, M, B, T with floor (x * 10) / 10. */
    juce::String formatTooltipValue (double);

    /** A tooltip value: formatTooltipValue, or "No data" when the value is missing (chartValue.ts MISSING_VALUE_LABEL). */
    juce::String tooltipValueText (std::optional<double>);

    /** "No data": a missing value in a tooltip or a stacked legend. */
    juce::String missingValueLabel();

    /** Charts/utils/styleUtils.ts measureYAxisWidth: the widest formatted tick plus 10, between 20 and 200; 40 when there
        are no ticks (hooks/cartesian/useYAxisWidth.ts DEFAULT_Y_AXIS_WIDTH). */
    int yAxisWidth (const std::vector<juce::String>& ticks, const juce::Font&);

    /** Charts/utils/constants.ts resolveTickCount: max (2, floor (height / 40)). */
    int tickCountFor (double height);

    struct XLabelOptions
    {
        double lineHeight = 15.0;   ///< label extra-small, 12 px at 1.25
        double maxHeight = 1.0e9;   ///< the band's cap, half the drawable height (MAX_X_AXIS_HEIGHT_SHARE)
        bool angled = false;        ///< the "angled" tickVariant; the OpenUI wrappers use "singleLine" (rulings, R-C2)
    };

    /** utils/xAxisLabelLayout.ts layoutXAxisLabels, condensed: which labels to draw (`interval`), how wide each may be
        before it is cut with an ellipsis, its rotation and the band height. */
    struct XLabelPlan
    {
        double angle = 0.0;   ///< degrees: 0, or -45 for angled labels
        int interval = 1;     ///< draw every interval-th label
        double labelWidth = 0.0;
        double height = 30.0;
    };

    XLabelPlan planXLabels (const std::vector<juce::String>& labels, double slotWidth, const juce::Font&, XLabelOptions = {});

    /** `text` cut to fit `width` with a trailing ellipsis glyph, or unchanged when it fits; empty when not even the
        ellipsis fits. */
    juce::String truncateToWidth (const juce::String& text, double width, const juce::Font&);

    /** The label extra-small face (12 px) the axes, legends and tooltip use. */
    juce::Font chartLabelFont();
}
