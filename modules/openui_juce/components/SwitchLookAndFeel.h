#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../theme/Theme.h"
#include <algorithm>

// How a CheckBoxGroup, RadioGroup or SwitchGroup row is drawn (design 6.10: "Switch drawn as a switch by a
// small LookAndFeel override"). The row is ONE ToggleButton whose bounds are the whole row, so a click on its
// description toggles it, as the reference's <label> does. JUCE's stock drawToggleButton draws one line of
// text and always a tick box; this override draws the box, switch or radio circle, the label and the
// description, from the properties the group puts on the button. A ToggleButton with none of them (any other
// control) is drawn by LookAndFeel_V4 unchanged.
//
// REFERENCE (tools/export-library/node_modules/@openuidev/react-ui 0.20.3, dist/styles/*.css; tokens in
// openui-defaults.css). Sizes in px:
//
//   what                        CSS                                                          px
//   row padding (all three)     checkBoxItem.css:46 / radioItem.css:63 / switchItem.css:87     2 top and bottom, 0 sides
//   box top offset              margin-top space-2xs (checkBoxItem.css:48, radioItem.css:65,
//                               switchItem.css:88)                                            4 (so y = 2 + 4 = 6)
//   checkbox                    checkBoxItem.css:48 width/height 16                           16 x 16, radius 4 (radius-xs)
//   radio                       radioItem.css:65 height/width 16; the svg is 16 (RadioItem.tsx:30);
//                               border circle r 6.5, inner circle r 4 (RadioItem.tsx:38-48)   16 x 16
//   switch                      switchItem.css:88 width 24, height 16, padding 2, border 1;
//                               thumb 10 (switchItem.css:92), travel 8 when checked (:93)      24 x 16
//   gap box to text             space-s (checkBoxItem.css:46, radioItem.css:63, switchItem.css:87)   8
//   label                       body-default 16/1.5 (checkBoxItem.css:54 ...)                 24 per line
//   description                 body-default 16/1.5 (checkBoxItem.css:56 ...)                 24 per line
//
// COLOURS are Milestone 5: the default LookAndFeel's toggle colours.

namespace openui::render
{
    inline constexpr int choiceRowPad = 2, choiceBoxTop = 6, choiceBoxSize = 16, choiceSwitchWidth = 24,
                         choiceSwitchThumb = 10, choiceSwitchTravel = 8, choiceTextGap = 8, choiceLineHeight = 24;

    inline juce::Font choiceFont (float pixels, bool bold = false)
    {
        return juce::Font (juce::FontOptions()
                               .withName (juce::Font::getDefaultSansSerifFontName())
                               .withStyle (bold ? "Bold" : "Regular")
                               .withPointHeight (pixels))
            .withExtraKerningFactor (-0.01f);
    }

    /** How many lines `text` takes wrapped at `width` (0 for no text). */
    inline int choiceLineCount (const juce::String& text, const juce::Font& font, int width)
    {
        if (text.isEmpty())
            return 0;

        juce::AttributedString s;
        s.append (text, font);
        s.setWordWrap (juce::AttributedString::byWord);
        juce::TextLayout layout;
        layout.createLayout (s, (float) std::max (1, width));
        return std::max (1, layout.getNumLines());
    }

    //==========================================================================
    class SwitchLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        // The properties a row's ToggleButton carries (juce::NamedValueSet on the button).
        static juce::Identifier kindProperty()         { return "openui.kind"; }          // "checkbox" | "radio" | "switch"
        static juce::Identifier descriptionProperty()  { return "openui.description"; }   // second text block
        static juce::Identifier labelLinesProperty()   { return "openui.labelLines"; }
        static juce::Identifier descLinesProperty()    { return "openui.descLines"; }

        void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool over, bool down) override
        {
            const auto kind = button.getProperties()[kindProperty()].toString();

            if (kind.isEmpty())
            {
                juce::LookAndFeel_V4::drawToggleButton (g, button, over, down);
                return;
            }

            const auto on = button.getToggleState();
            const auto enabled = button.isEnabled();
            const auto tick = button.findColour (juce::ToggleButton::tickColourId);
            const auto off = button.findColour (juce::ToggleButton::tickDisabledColourId);

            if (kind == "switch")
            {
                ++switchDraws;
                const juce::Rectangle<float> track (0.0f, (float) choiceBoxTop, (float) choiceSwitchWidth, (float) choiceBoxSize);
                g.setColour ((on ? tick : off).withMultipliedAlpha (enabled ? 1.0f : 0.5f));
                g.fillRoundedRectangle (track, track.getHeight() * 0.5f);   // a pill: half the height is a shape, not a corner
                g.setColour (button.findColour (juce::ToggleButton::textColourId).withAlpha (0.4f));
                g.drawRoundedRectangle (track.reduced (0.5f), track.getHeight() * 0.5f, 1.0f);
                const auto thumbX = 3.0f + (on ? (float) choiceSwitchTravel : 0.0f);   // border 1 + padding 2
                g.setColour (theme::themeOf (button).field);   // the thumb: the lightest surface
                g.fillEllipse (thumbX, (float) choiceBoxTop + 3.0f, (float) choiceSwitchThumb, (float) choiceSwitchThumb);
            }
            else if (kind == "radio")
            {
                ++radioDraws;
                const juce::Rectangle<float> circle (0.0f, (float) choiceBoxTop, (float) choiceBoxSize, (float) choiceBoxSize);
                g.setColour (on ? tick : off);
                g.drawEllipse (circle.reduced (0.5f), 1.0f);

                if (on)
                    g.fillEllipse (circle.reduced (4.0f));   // the inner circle, r 4 (RadioItem.tsx:46-50)
            }
            else
            {
                ++boxDraws;
                drawTickBox (g, button, 0.0f, (float) choiceBoxTop, (float) choiceBoxSize, (float) choiceBoxSize,
                             on, enabled, over, down);
            }

            const auto textX = (kind == "switch" ? choiceSwitchWidth : choiceBoxSize) + choiceTextGap;
            const auto textW = std::max (1, button.getWidth() - textX);
            const auto labelLines = (int) button.getProperties()[labelLinesProperty()];
            const auto descLines = (int) button.getProperties()[descLinesProperty()];
            g.setColour (button.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (enabled ? 1.0f : 0.5f));
            g.setFont (choiceFont (16.0f));

            if (labelLines > 0)
                g.drawFittedText (button.getButtonText(), textX, choiceRowPad, textW, labelLines * choiceLineHeight,
                                  juce::Justification::topLeft, labelLines, 1.0f);

            if (descLines > 0)
            {
                g.setColour (enabled ? theme::secondaryInkOf (button) : button.findColour (juce::ToggleButton::textColourId).withAlpha (0.35f));   // the description: the theme's secondary ink
                g.drawFittedText (button.getProperties()[descriptionProperty()].toString(), textX,
                                  choiceRowPad + labelLines * choiceLineHeight, textW, descLines * choiceLineHeight,
                                  juce::Justification::topLeft, descLines, 1.0f);
            }
        }

        // For the tests: how many rows of each kind this look has drawn.
        int switchDraws = 0, radioDraws = 0, boxDraws = 0;
    };
}
