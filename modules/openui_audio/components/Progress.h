#pragma once

#include <openui_juce/openui_juce.h>

namespace openui::audio
{
    /** `Progress(value, max, label?)`: a horizontal bar in Sixteen's light look (docs/mockups/light/NOTES.md): a hairline
        track, a graphite fill `value` of `max` long, the label as a tiny uppercase line above it and "7.6 of 26" beside it.
        `value` is any number, a `$variable` or a computed one; it is only shown, never written. Registered through the same
        API a third party would use (R11). */
    void registerProgress (render::ComponentRegistry&);

    /** The bar. Public so a host or test can ask what it shows. */
    class Progress final : public render::RenderedComponent
    {
    public:
        /** `value` over `max`, between 0 and 1; 0 when either is not a usable number or `max` is not above 0. */
        double fraction() const  { return shownFraction; }
        juce::String labelText() const  { return label; }
        juce::String valueText() const;

        void update (const render::ComponentProps&, const render::RenderContext&) override;
        int getPreferredWidth (int maxWidth) override;
        int getPreferredHeight (int width) override;
        void paint (juce::Graphics&) override;

    private:
        double shownValue = 0.0, shownMax = 0.0, shownFraction = 0.0;
        juce::String label;
    };
}
