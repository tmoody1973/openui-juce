#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>
#include "../theme/Theme.h"

namespace openui::render
{
    /** A Label whose text colour is the look's text colour faded by `alpha`, or one fixed colour, kept right as the look changes.

        A component's `update()` runs before it has a parent, when `findColour` answers from the default look, not the Panel's.
        JUCE does not call `lookAndFeelChanged` when a component is added to a parent, so the colour is re-derived on both
        `parentHierarchyChanged` and `lookAndFeelChanged`. Each derivation starts from the look's own colour, never from this label's earlier answer, so it is
        idempotent (the fade never compounds) and a repeat with nothing changed repaints nothing. A label never given a tone is left alone. */
    class ToneLabel : public juce::Label
    {
    public:
        /** The text in `fixed` when given, else the look's text colour with its alpha multiplied by `alpha`. */
        void setTone (std::optional<juce::Colour> fixed, float alpha = 1.0f)
        {
            secondary = false;
            role = nullptr;
            fixedColour = fixed;
            fade = alpha;
            managed = true;
            apply();
        }

        /** The look's secondary text colour (`theme::secondaryInkOf`: the `secondaryInk` token under the theme). Subtitles,
            descriptions, hints. Kept right as the look changes, like any other tone. */
        void setSecondary()
        {
            role = nullptr;
            fixedColour.reset();
            fade = 1.0f;
            secondary = true;
            managed = true;
            apply();
        }

        /** The `ink` of one of the theme's role tones (`&theme::Tokens::danger`): error text, a falling metric. Under a host
            look it reads the light tokens, as `themeOf` does. */
        void setRole (const theme::Tone theme::Tokens::* tone)
        {
            role = tone;
            secondary = false;
            fixedColour.reset();
            fade = 1.0f;
            managed = true;
            apply();
        }

        /** Back to the look's own text colour. */
        void clearTone()
        {
            managed = false;
            secondary = false;
            role = nullptr;
            removeColour (juce::Label::textColourId);
        }

        /** A child that draws the text instead of the label (a markdown view). The label then paints nothing itself, keeps its text
            for a screen reader, and gives the child its whole area. */
        void setOverlay (juce::Component* child)
        {
            overlay = child;
            resized();
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            if (overlay == nullptr)
                juce::Label::paint (g);
        }

        void resized() override
        {
            juce::Label::resized();

            if (overlay != nullptr)
                overlay->setBounds (getLocalBounds());
        }

        void lookAndFeelChanged() override
        {
            juce::Label::lookAndFeelChanged();
            apply();
        }

        void parentHierarchyChanged() override
        {
            juce::Label::parentHierarchyChanged();
            apply();
        }

        /** True for text the reference fades on purpose (a subtitle, a description, a hint): the sweep holds it to 3:1, not 4.5:1. */
        bool isSecondary() const  { return managed && (secondary || (! fixedColour && fade < 1.0f)); }

    private:
        /** Sets the colour only when it differs from what is set, so a repeated call repaints nothing. The base is the look's
            own text colour (never this label's earlier answer), so the fade cannot compound. */
        void apply()
        {
            if (! managed)
                return;

            const auto target = secondary    ? theme::secondaryInkOf (*this)
                              : role         ? (theme::themeOf (*this).*role).ink
                              : fixedColour  ? *fixedColour
                                             : getLookAndFeel().findColour (juce::Label::textColourId).withMultipliedAlpha (fade);

            if (! isColourSpecified (juce::Label::textColourId) || findColour (juce::Label::textColourId) != target)
                setColour (juce::Label::textColourId, target);
        }

        juce::Component* overlay = nullptr;
        std::optional<juce::Colour> fixedColour;
        float fade = 1.0f;
        const theme::Tone theme::Tokens::* role = nullptr;
        bool managed = false, secondary = false;
    };
}
