#pragma once

#include <openui_juce/openui_juce.h>

// The theme swatch sheet (design 6.2, Task 0.8): every token of the three themes on one sheet, so Tarik can approve
// them side by side. A painted native view, not an .oui sample. Each column is painted from `theme::tokensFor (set)`
// directly, so it does not depend on the gallery's current theme. Each swatch is labelled with its token name and hex,
// and each text or outline pair with its measured WCAG contrast ratio. In high contrast the series marks (dash and
// marker) are drawn as a short sample line.

namespace openui::gallery
{
    class SwatchSheet final : public juce::Component
    {
    public:
        struct Swatch
        {
            juce::String name;       // the Tokens field, e.g. "chart[3]", "devicePads", "success", "ink"
            juce::String note;       // a plain-words gloss ("drum pads"), else empty
            juce::String group;      // the section it sits in
            juce::Colour colour;
            bool hasRatio = false;   // true when the swatch is half of a text or outline pair
            double ratio = 0.0;      // WCAG 2 contrast of `fg` drawn over `bg`
            juce::String pair;       // what the ratio is against, e.g. "vs panel", "ink on it"
            int markIndex = -1;      // 0..10 for a series mark (high contrast only), else -1
        };

        SwatchSheet();

        /** Every swatch of one theme's column, in the order painted. */
        const std::vector<Swatch>& swatches (theme::Theme) const;

        /** The number of swatches in one theme's column: 11 chart + 4 device + 8 role tones + 20 surfaces and inks, plus
            the 11 series marks in high contrast. The no-argument form is all three columns. */
        int swatchCount (theme::Theme) const;
        int swatchCount() const;

        /** Where theme `index` (0 light, 1 dark, 2 high contrast) paints its column, in this component's coordinates. */
        juce::Rectangle<int> columnBounds (int index) const;

        void paint (juce::Graphics&) override;

    private:
        struct Placed { juce::Rectangle<int> cell; int swatch; };   // cell relative to the column; swatch indexes the theme's list
        struct Header { juce::Rectangle<int> area; juce::String text; };
        struct Column { std::vector<Swatch> swatches; std::vector<Placed> placed; std::vector<Header> headers; };

        void build (int index, theme::Theme);
        void paintColumn (juce::Graphics&, int index, theme::Theme) const;

        std::array<Column, 3> columns;
        int columnHeight = 0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SwatchSheet)
    };
}
