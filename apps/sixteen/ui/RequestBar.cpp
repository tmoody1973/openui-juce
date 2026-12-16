#include "RequestBar.h"

namespace sixteen::ui
{
    namespace
    {
        // docs/mockups/light/1-empty.html .ask: padding 0 24, gap 12; the field 44 px, 14 px text, 14 px inset; Build 44 px.
        constexpr int padX = 24, gap = 12, controlHeight = 44, fieldInset = 14;
        const juce::String askLabel { "ASK" };
    }

    RequestField::Outline RequestField::outline (bool focused) const
    {
        const auto& t = openui::theme::themeOf (*this);
        return focused ? Outline { t.accent, 1.5f, t.radiusMedium } : Outline { t.hairline, 1.0f, t.radiusMedium };
    }

    // The theme's own TextEditor background and outline are made transparent in RequestBar::lookAndFeelChanged; these
    // draw the mockup's instead. TextEditor repaints itself on focus change, so the border follows focus.
    void RequestField::paint (juce::Graphics& g)
    {
        g.setColour (openui::theme::themeOf (*this).field);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), outline (false).radius);
    }

    void RequestField::paintOverChildren (juce::Graphics& g)
    {
        juce::TextEditor::paintOverChildren (g);   // the placeholder, in `hint`

        const auto o = outline (hasKeyboardFocus (true));
        g.setColour (o.colour);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (o.thickness / 2.0f), o.radius, o.thickness);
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

    // The field's text colours from the tokens. Its fill and border are RequestField's own, so the look and feel draws none.
    void RequestBar::lookAndFeelChanged()
    {
        const auto& t = openui::theme::themeOf (*this);
        request.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        request.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        request.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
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
