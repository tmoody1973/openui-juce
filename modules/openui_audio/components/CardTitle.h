#pragma once

#include <openui_juce/openui_juce.h>

namespace openui::audio
{
    /** The font of a Knob's name (and of a CardTitle): the theme's `tiny` role, tracked capitals. */
    juce::Font captionFont (const theme::Tokens&);

    /** `CardTitle(text)`: the tiny tracked capitals that head a card in docs/mockups/light/2-pads.html ("GROOVE"), drawn in
        the Knob caption's font, size, tracking and ink. No standard component has that look. Registered through R11. */
    void registerCardTitle (render::ComponentRegistry&);

    class CardTitle final : public render::RenderedComponent
    {
    public:
        juce::String shownText() const  { return text.toUpperCase(); }
        juce::Font font() const;

        void update (const render::ComponentProps&, const render::RenderContext&) override;
        int getPreferredWidth (int maxWidth) override;
        int getPreferredHeight (int width) override;
        void paint (juce::Graphics&) override;

    private:
        juce::String text;
    };
}
