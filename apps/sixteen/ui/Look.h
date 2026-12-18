#pragma once

#include <openui_juce/openui_juce.h>

#include <cmath>
#include <memory>

/** What Sixteen's window draws with, from the light mockups (docs/mockups/light/1-empty.html): the system faces at CSS
    sizes, and the two-tone square key. Colours always come from `openui::theme::themeOf`, read in paint(). */
namespace sixteen::ui
{
    /** `px` is the CSS font-size; 600 and up is bold (the faces have no semibold JUCE can name); `trackingPx` is CSS
        letter-spacing. */
    inline juce::Font font (float px, int weight = 400, float trackingPx = 0.0f, bool mono = false)
    {
        return juce::Font (juce::FontOptions()
                               .withName (mono ? juce::Font::getDefaultMonospacedFontName() : juce::Font::getDefaultSansSerifFontName())
                               .withStyle (weight >= 600 ? "Bold" : "Regular")
                               .withPointHeight (px))
            .withExtraKerningFactor (trackingPx / px);
    }

    /** `.tiny`: 9.5 px, 600, 1.1 px tracking, uppercase. */
    inline juce::Font tinyFont()  { return font (9.5f, 600, 1.1f); }

    /** A square key (`.k`, `.build`). Graphite (`key` on `keyInk`) when it is primary or its toggle state is on, else light
        (`functionKey` on `ink`). An optional Lucide icon follows the text, 8 px after it. */
    class Key final : public juce::Button
    {
    public:
        enum class Style { function, primary };

        Key (const juce::String& text, juce::Font f, juce::Justification j, int paddingX, Style s = Style::function)
            : juce::Button (text), face (std::move (f)), justification (j), padding (paddingX), style (s)
        {
            setWantsKeyboardFocus (false);   // the request field keeps the keyboard; pad keys never land on a key
        }

        /** Lets the text wrap to at most `n` lines inside the key (1, the default, is one line with an ellipsis). */
        void setMaxLines (int n)  { maxLines = n; repaint(); }

        /** True when the text is laid out whole: no more than `maxLines` lines, none cut short. */
        bool textFitsWhole() const  { return layoutText().getNumLines() <= maxLines; }

        void setIcon (const juce::String& lucideName)  { icon = openui::render::IconSet::find (lucideName); repaint(); }

        void paintButton (juce::Graphics& g, bool highlighted, bool down) override
        {
            const auto& t = openui::theme::themeOf (*this);
            const bool dark = style == Style::primary || getToggleState();
            const auto bounds = getLocalBounds().toFloat();
            const auto radius = getHeight() >= 40 ? t.radiusMedium : t.radiusSmall;   // 3 px on Build (44 px), 2 px on .k

            auto fill = dark ? t.key : t.functionKey;
            fill = down ? fill.darker (0.12f) : highlighted ? fill.brighter (0.04f) : fill;
            g.setColour (fill);
            g.fillRoundedRectangle (bounds, radius);

            const auto ink = dark ? t.keyInk : t.ink;
            const auto area = contentArea();

            g.setColour (ink);
            g.setFont (face);

            if (maxLines > 1)
            {
                const auto layout = layoutText (ink);
                const auto box = textArea();
                layout.draw (g, box.withY (box.getCentreY() - layout.getHeight() / 2.0f).withHeight (layout.getHeight()));
            }
            else
                g.drawText (getButtonText(), textArea(), juce::Justification::centredLeft, true);

            if (icon != nullptr)
            {
                openui::render::IconSet::tint (*icon, ink);
                const auto box = juce::Rectangle<float> (iconSize(), iconSize()).withCentre ({ area.getRight() - iconSize() / 2, area.getCentreY() });
                icon->drawWithin (g, box, juce::RectanglePlacement::centred, 1.0f);
            }
        }

        /** Where the text is drawn: inside the padding, left of the icon and its gap. Narrower than the text = an ellipsis. */
        juce::Rectangle<float> textArea() const  { return contentArea().withTrimmedRight (iconGap() + iconSize()); }

        /** The width that shows the text and icon whole: padding, text, gap, icon, padding. */
        int idealWidth() const
        {
            return (int) std::ceil (juce::GlyphArrangement::getStringWidth (face, getButtonText()) + iconGap() + iconSize()) + 2 * padding;
        }

    private:
        juce::TextLayout layoutText (juce::Colour colour = juce::Colours::black) const
        {
            juce::AttributedString text;
            text.setJustification (juce::Justification::centredLeft);
            text.setWordWrap (juce::AttributedString::byWord);
            text.append (getButtonText(), face, colour);
            juce::TextLayout layout;
            layout.createLayout (text, textArea().getWidth());
            return layout;
        }

        float iconSize() const  { return icon != nullptr ? 16.0f : 0.0f; }
        float iconGap() const   { return icon != nullptr ? 8.0f : 0.0f; }

        /** Text and icon together: centred inside the padding when the key is centred, else from its left edge. */
        juce::Rectangle<float> contentArea() const
        {
            auto area = getLocalBounds().toFloat().reduced ((float) padding, 0.0f);
            const auto content = juce::GlyphArrangement::getStringWidth (face, getButtonText()) + iconGap() + iconSize();

            if (justification.testFlags (juce::Justification::horizontallyCentred))
                area = area.withSizeKeepingCentre (juce::jmin (area.getWidth(), content), area.getHeight());

            return area;
        }

        juce::Font face;
        juce::Justification justification;
        int padding;
        Style style;
        int maxLines = 1;
        std::unique_ptr<juce::Drawable> icon;
    };
}
