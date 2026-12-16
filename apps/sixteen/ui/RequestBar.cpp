#include "RequestBar.h"

namespace sixteen::ui
{
    namespace
    {
        // docs/mockups/light/1-empty.html .ask: padding 0 24, gap 12; the field 44 px, 14 px text, 14 px inset; Build 44 px.
        constexpr int padX = 24, gap = 12, controlHeight = 44, fieldInset = 14;
        const juce::String askLabel { "ASK" };
    }

    RequestBar::RequestBar()
    {
        request.setMultiLine (false);
        request.setReturnKeyStartsNewLine (false);
        request.setFont (font (14.0f));
        request.setIndents (fieldInset, 0);
        request.setJustification (juce::Justification::centredLeft);
        request.setTitle ("Request");
        request.onReturnKey = [this] { askToBuild(); };
        request.onEscapeKey = [this] { if (onCancel != nullptr) onCancel(); };
        addAndMakeVisible (request);

        build.setIcon ("corner-down-left");   // the Enter key (NOTES.md, screen 1)
        build.onClick = [this] { askToBuild(); };
        addAndMakeVisible (build);
        lookAndFeelChanged();
    }

    void RequestBar::askToBuild()
    {
        if (onBuild != nullptr)
            onBuild (request.getText());
    }

    // The field's colours from the tokens: --field ground, --hair outline, --accent while focused, --hint placeholder.
    void RequestBar::lookAndFeelChanged()
    {
        const auto& t = openui::theme::themeOf (*this);
        request.setColour (juce::TextEditor::backgroundColourId, t.field);
        request.setColour (juce::TextEditor::outlineColourId, t.hairline);
        request.setColour (juce::TextEditor::focusedOutlineColourId, t.accent);
        request.setColour (juce::TextEditor::textColourId, t.ink);
        request.setColour (juce::TextEditor::highlightColourId, t.selection);
        request.setColour (juce::CaretComponent::caretColourId, t.ink);
        request.applyColourToAllText (t.ink);
        request.setTextToShowWhenEmpty (placeholder, t.hint);
    }

    void RequestBar::resized()
    {
        auto row = getLocalBounds().reduced (padX, 0).withSizeKeepingCentre (getWidth() - 2 * padX, controlHeight);
        row.removeFromLeft (juce::roundToInt (juce::GlyphArrangement::getStringWidth (tinyFont(), askLabel)) + gap);
        const auto buildWidth = juce::roundToInt (juce::GlyphArrangement::getStringWidth (font (14.0f, 600), "Build")) + 8 + 16 + 2 * 16;
        build.setBounds (row.removeFromRight (buildWidth));
        row.removeFromRight (gap);
        request.setBounds (row);
    }

    void RequestBar::paint (juce::Graphics& g)
    {
        const auto& t = openui::theme::themeOf (*this);
        g.fillAll (t.ground);
        g.setColour (t.hairline);
        g.fillRect (0, 0, getWidth(), 1);   // border-top: 1px solid var(--hair)

        g.setColour (t.muted);
        g.setFont (tinyFont());
        g.drawText (askLabel, padX, 0, getWidth(), getHeight(), juce::Justification::centredLeft, false);
    }
}
