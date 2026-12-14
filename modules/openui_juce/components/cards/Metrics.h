#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>
#include <vector>

namespace openui::render::cards
{
    /** Which tone a metric's trend is painted in. `none` when there is no trend node at all. */
    enum class MetricTone { none, success, danger, neutral };

    /** What MetricIndicatorInline and MetricIndicatorWithStrikethrough show, for tests and the contrast sweep. Positions are in the
        component's own coordinates. */
    struct MetricView
    {
        virtual ~MetricView() = default;

        virtual juce::String valueText() const = 0;
        virtual juce::String trendText() const = 0;      // "" when the trend is absent
        virtual juce::String previousText() const = 0;   // "" unless the struck variant has one
        virtual juce::String subtextText() const = 0;
        virtual MetricTone trendTone() const = 0;
        virtual juce::Colour trendInk() const = 0;       // the colour the trend paints in now
        virtual juce::Colour subtextInk() const = 0;
        virtual juce::Rectangle<int> subtextBounds() const = 0;
        virtual juce::Rectangle<int> trendBounds() const = 0;
        virtual juce::Rectangle<int> previousBounds() const = 0;

        /** The hand-drawn strike across previousValue: empty when there is none. */
        virtual std::optional<juce::Line<float>> strikeLine() const = 0;   // the first line's

        /** One horizontal line per wrapped line of previousValue, each as long as that line's glyphs. */
        virtual std::vector<juce::Line<float>> strikeLines() const = 0;

        /** Test hook: paint without the strike, to compare against a render with it. */
        virtual void setStrikeDrawn (bool drawn) = 0;
        virtual float previousBaselineY() const = 0;
        virtual float previousAscent() const = 0;
    };
}
