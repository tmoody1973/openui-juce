#pragma once

#include "Shared.h"
#include "Standard.h"
#include "IconSet.h"

#include <algorithm>
#include <cmath>
#include <optional>

// The Button's face, sizes and width, shared by Buttons.cpp and Images.cpp (ImageGallery's Show All is `<Button variant="primary" size="small">`,
// ImageGallery.js line 41). The look and size tables are documented at the top of Buttons.cpp.
// ponytail: the helpers sit in an unnamed namespace as they did in Buttons.cpp; the module is one translation unit, so there is one copy.

namespace openui::render
{
    namespace
    {
        //======================================================================
        enum class ButtonVariant { primary, secondary, tertiary };

        struct ButtonSizeSpec
        {
            int height, padX, iconSide;
            float fontPixels;   // no corner here: a square Button takes the theme's radiusSmall in paint (Theme.h, Ruling 1)
        };

        // The table above, in code. Index: extra-small, small, medium, large.
        constexpr ButtonSizeSpec buttonSizes[] = { { 28, 8, 14, 14.0f }, { 32, 10, 16, 14.0f },
                                                   { 36, 10, 16, 16.0f }, { 40, 12, 16, 16.0f } };
        constexpr int buttonMediumIndex = 2;
        constexpr int buttonGap = 12;      // space-m
        constexpr int iconPixels = 14;     // IconWrapper
        constexpr float buttonLetterSpacingEm = -0.01f;

        int buttonSizeIndex (const juce::String& name)
        {
            if (name == "extra-small")  return 0;
            if (name == "small")        return 1;
            if (name == "large")        return 3;

            return buttonMediumIndex;   // "medium", unset, or unknown
        }

        ButtonVariant buttonVariantFrom (const juce::var& v, ButtonVariant fallback)
        {
            const auto name = v.toString();

            if (name == "primary")                       return ButtonVariant::primary;
            if (name == "secondary")                     return ButtonVariant::secondary;
            if (name == "tertiary" || name == "ghost")   return ButtonVariant::tertiary;

            return fallback;
        }

        double buttonLuminance (juce::Colour c)
        {
            const auto lin = [] (float v) { return v <= 0.03928f ? (double) v / 12.92 : std::pow (((double) v + 0.055) / 1.055, 2.4); };
            return 0.2126 * lin (c.getFloatRed()) + 0.7152 * lin (c.getFloatGreen()) + 0.0722 * lin (c.getFloatBlue());
        }

        /** WCAG 2 contrast of `text` over an opaque `fill`. */
        double buttonContrast (juce::Colour text, juce::Colour fill)
        {
            const auto a = buttonLuminance (fill.overlaidWith (text)), b = buttonLuminance (fill);
            return (std::max (a, b) + 0.05) / (std::min (a, b) + 0.05);
        }

        juce::Font buttonFont (float pixels)
        {
            return juce::Font (juce::FontOptions()
                                   .withName (juce::Font::getDefaultSansSerifFontName())
                                   .withStyle ("Regular")
                                   .withPointHeight (pixels))
                .withExtraKerningFactor (buttonLetterSpacingEm);
        }

        /** The width of a Button of size `sizeIndex` showing `label`, at most `maxWidth`: the label, both paddings and the 1 px borders.
            The Button and ImageGallery's Show All both size themselves with it. */
        inline int buttonPreferredWidth (int sizeIndex, const juce::String& label, int maxWidth)
        {
            const auto& size = buttonSizes[sizeIndex];
            const auto text = (int) std::ceil (juce::GlyphArrangement::getStringWidth (buttonFont (size.fontPixels), label));
            return std::min (std::max (0, maxWidth), text + 2 * size.padX + 2);
        }

        //======================================================================
        /** What a face looks like; set by the component on each update. */
        struct ButtonLook
        {
            ButtonVariant variant = ButtonVariant::primary;
            bool destructive = false, circle = false;
            int sizeIndex = buttonMediumIndex;
        };

        /** The click target. `faceClicked` may delete the face's owner and the face with it. */
        struct ButtonActivation
        {
            virtual ~ButtonActivation() = default;
            virtual void faceClicked() = 0;
        };

        /** The one control behind Button and IconButton: a TextButton whose paint is done here, because the
            reference's variants, sizes and radii are not LookAndFeel_V4's. With an icon it draws the icon
            instead of the text. */
        class ButtonFace final : public juce::TextButton, public InkProbe
        {
        public:
            ButtonFace()  { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

            void setLook (const ButtonLook& l)
            {
                if (l.variant != look.variant || l.destructive != look.destructive || l.circle != look.circle
                    || l.sizeIndex != look.sizeIndex)
                {
                    look = l;
                    repaint();
                }
            }

            /** Takes the icon (or null); drawn tinted to the text colour. */
            void setIcon (std::unique_ptr<juce::Drawable> d)
            {
                icon = std::move (d);
                iconTint = IconSet::currentColourStandIn();
                repaint();
            }

            bool hasIcon() const  { return icon != nullptr; }

            ButtonActivation* target = nullptr;

            void clicked() override
            {
                if (target != nullptr)
                    target->faceClicked();   // last: it may delete this button
            }

            struct Colours { juce::Colour fill, border, text; };

            /** The variant's colours from the look in force now. A primary fill that does not carry its ink at 4.5:1 (the
                light scheme's white on 0xff42a2c8 is 2.9:1) is darkened until it does: derived from the look, not a constant. */
            Colours colours (bool over, bool down) const
            {
                const auto& tokens = theme::themeOf (*this);
                const auto red = tokens.danger.accent;       // the fill and the line of a destructive Button
                const auto redInk = tokens.danger.ink;       // its text on the ground
                const bool destructive = look.destructive;
                juce::Colour fill, border, text;

                switch (look.variant)
                {
                    case ButtonVariant::primary:
                        fill = destructive ? red : findColour (juce::TextButton::buttonOnColourId);
                        border = fill;
                        text = destructive ? tokens.onPrimary : findColour (juce::TextButton::textColourOnId);
                        break;

                    case ButtonVariant::secondary:
                        fill = destructive ? red.withAlpha (0.12f) : juce::Colours::transparentBlack;
                        text = destructive ? redInk : findColour (juce::TextButton::textColourOffId);
                        border = destructive ? red : buttonOutlineWash (findColour (juce::GroupComponent::outlineColourId), text);
                        break;

                    case ButtonVariant::tertiary:
                        fill = juce::Colours::transparentBlack;
                        border = juce::Colours::transparentBlack;
                        text = destructive ? redInk : findColour (juce::TextButton::textColourOffId);
                        break;
                }

                const bool enabled = isEnabled();

                if (look.variant == ButtonVariant::primary)
                {
                    fill = (enabled && down) ? fill.darker (0.2f) : (enabled && over) ? fill.brighter (0.1f) : fill;

                    for (int i = 0; i < 30 && buttonContrast (text, fill) < 4.5; ++i)
                        fill = fill.darker (0.1f);

                    border = fill;
                }

                return { fill, border, text };
            }

            std::optional<juce::Colour> paintedInk() const override
            {
                if (icon != nullptr || getButtonText().isEmpty())
                    return std::nullopt;

                return colours (false, false).text.withMultipliedAlpha (isEnabled() ? 1.0f : 0.5f);
            }

            void paintButton (juce::Graphics& g, bool over, bool down) override
            {
                const bool enabled = isEnabled();
                const auto [fill, border, text] = colours (over, down);
                const auto size = buttonSizes[look.sizeIndex];
                const auto bounds = getLocalBounds().toFloat();
                const auto& tokens = theme::themeOf (*this);
                // A circle's half height is a shape, not a corner; a square Button has the theme's key and button corner.
                const auto radius = look.circle ? bounds.getHeight() * 0.5f : tokens.radiusSmall;

                const auto alpha = enabled ? 1.0f : 0.5f;

                g.setColour (fill.withMultipliedAlpha (alpha));
                g.fillRoundedRectangle (bounds.reduced (0.5f), radius);

                if (enabled && look.variant != ButtonVariant::primary && (over || down))
                {
                    g.setColour (text.withAlpha (down ? 0.16f : 0.08f));
                    g.fillRoundedRectangle (bounds.reduced (0.5f), radius);
                }

                g.setColour (border.withMultipliedAlpha (alpha));
                g.drawRoundedRectangle (bounds.reduced (0.5f), radius, 1.0f);

                const auto ink = text.withMultipliedAlpha (alpha);

                if (icon != nullptr)
                {
                    icon->replaceColour (iconTint, ink);
                    iconTint = ink;
                    const auto side = (float) size.iconSide;
                    icon->drawWithin (g, juce::Rectangle<float> (side, side).withCentre (bounds.getCentre()),
                                      juce::RectanglePlacement::centred, 1.0f);
                }
                else
                {
                    g.setColour (ink);
                    g.setFont (buttonFont (size.fontPixels));
                    // button.css: `display:flex; align-items:center`, no justify-content: the label sits at the
                    // start, after padding and the 1 px border, centred vertically.
                    g.drawText (getButtonText(), getLocalBounds().reduced (size.padX + 1, 0),
                                juce::Justification::centredLeft, false);
                }

                if (hasKeyboardFocus (false))   // a ring in the theme's focus colour, the same 2 px in every theme (decision 008)
                {
                    g.setColour (tokens.focus);
                    g.drawRoundedRectangle (bounds.reduced (tokens.focusWidth * 0.5f), std::max (0.0f, radius - tokens.focusWidth * 0.5f), tokens.focusWidth);
                }
            }

        private:
            ButtonLook look;
            std::unique_ptr<juce::Drawable> icon;
            juce::Colour iconTint;
        };
    }
}
