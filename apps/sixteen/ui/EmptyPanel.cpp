#include "EmptyPanel.h"

namespace sixteen::ui
{
    namespace
    {
        // docs/mockups/light/1-empty.html: a column, gap 14, centred; the headline 40 px bold, line-height 1.1, -0.8 px; the
        // body 15 px, line-height 1.5, at most 460 px wide (two lines); the keys 288 x 48, two to a row, 2 px apart, after a
        // 10 px margin. More requests than the mockup's four just add rows.
        constexpr int gap = 14, bodyWidth = 460, keyWidth = 288, keyHeight = 48, keyMargin = 10, keyGap = 2, keyColumns = 2;
        constexpr float bodySize = 15.0f, bodyLine = 22.5f;
        constexpr int tinyLine = 12, headlineLine = 44, bodyLines = 2;
        constexpr int textHeight = tinyLine + gap + headlineLine + gap + (int) (bodyLines * bodyLine);

        juce::Font headlineFont()  { return font (40.0f, 700, -0.8f); }
    }

    EmptyPanel::EmptyPanel() = default;

    void EmptyPanel::setSuggestions (const std::vector<juce::String>& requests)
    {
        keys.clear();

        for (const auto& request : requests)
        {
            auto* key = keys.add (new Key (request, font (14.0f, 500), juce::Justification::centredLeft, 14));
            key->setMaxLines (2);   // a long request wraps to two lines inside the 288 x 48 key
            key->onClick = [this, request] { if (onSuggestion != nullptr) onSuggestion (request); };
            addAndMakeVisible (key);
        }

        resized();
        repaint();
    }

    int EmptyPanel::blockHeight() const
    {
        const auto rows = (keys.size() + keyColumns - 1) / keyColumns;
        return rows == 0 ? 0 : rows * keyHeight + (rows - 1) * keyGap;
    }

    juce::Rectangle<int> EmptyPanel::column() const
    {
        const auto height = textHeight + (keys.isEmpty() ? 0 : gap + keyMargin + blockHeight());
        return getLocalBounds().withSizeKeepingCentre (juce::jmin (getWidth(), bodyWidth), height);
    }

    void EmptyPanel::resized()
    {
        const auto block = column().removeFromBottom (blockHeight()).withSizeKeepingCentre (keyColumns * keyWidth + keyGap, blockHeight());

        for (int i = 0; i < keys.size(); ++i)
            keys[i]->setBounds (block.getX() + (i % keyColumns) * (keyWidth + keyGap), block.getY() + (i / keyColumns) * (keyHeight + keyGap),
                                keyWidth, keyHeight);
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
