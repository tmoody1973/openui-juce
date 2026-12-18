#include "EmptyPanel.h"

namespace sixteen::ui
{
    namespace
    {
        // docs/mockups/light/1-empty.html: a column, gap 14, centred; the headline 40 px bold, line-height 1.1, -0.8 px; the
        // body 15 px, line-height 1.5, at most 460 px wide (two lines); the key 288 x 48 after a 10 px margin.
        constexpr int gap = 14, bodyWidth = 460, keyWidth = 288, keyHeight = 48, keyMargin = 10;
        constexpr float bodySize = 15.0f, bodyLine = 22.5f;
        constexpr int tinyLine = 12, headlineLine = 44, bodyLines = 2;
        constexpr int columnHeight = tinyLine + gap + headlineLine + gap + (int) (bodyLines * bodyLine) + gap + keyMargin + keyHeight;

        juce::Font headlineFont()  { return font (40.0f, 700, -0.8f); }
    }

    EmptyPanel::EmptyPanel()
    {
        suggestion.onClick = [this] { if (onSuggestion != nullptr) onSuggestion (suggestionRequest); };
        addAndMakeVisible (suggestion);
    }

    juce::Rectangle<int> EmptyPanel::column() const
    {
        return getLocalBounds().withSizeKeepingCentre (juce::jmin (getWidth(), bodyWidth), columnHeight);
    }

    void EmptyPanel::resized()
    {
        suggestion.setBounds (column().removeFromBottom (keyHeight).withSizeKeepingCentre (keyWidth, keyHeight));
    }

    void EmptyPanel::paint (juce::Graphics& g)
    {
        const auto& t = openui::theme::themeOf (*this);

        // border: 1px dashed var(--dashed) (#A8A196), radius 4.
        juce::Path outline;
        outline.addRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), t.radiusLarge);
        juce::Path dashed;
        const float dashes[] = { 4.0f, 3.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (t.dashedOutline);
        g.fillPath (dashed);

        auto area = column();

        g.setColour (t.muted);
        g.setFont (tinyFont());
        g.drawText ("PANEL EMPTY", area.removeFromTop (tinyLine), juce::Justification::centred, false);
        area.removeFromTop (gap);

        g.setColour (t.ink);
        g.setFont (headlineFont());
        g.drawText (headline, area.removeFromTop (headlineLine).expanded (200, 0), juce::Justification::centred, false);
        area.removeFromTop (gap);

        const auto bodyFont = font (bodySize);
        const auto bodyArea = area.removeFromTop ((int) (bodyLines * bodyLine));
        g.setColour (t.muted);
        g.setFont (bodyFont);
        const auto baseline = (float) bodyArea.getY() + (bodyLine + bodyFont.getAscent() - bodyFont.getDescent()) / 2.0f;
        g.drawMultiLineText (body, bodyArea.getX(), juce::roundToInt (baseline), bodyArea.getWidth(), juce::Justification::centred,
                             bodyLine - bodyFont.getHeight());
    }
}
