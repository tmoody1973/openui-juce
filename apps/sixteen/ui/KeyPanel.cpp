#include "KeyPanel.h"

namespace sixteen::ui
{
    namespace
    {
        // The request bar's measures, smaller: 16 px padding, 8 px between rows, a 32 px field and 28 px keys (.k).
        constexpr int pad = 16, rowGap = 8, lineHeight = 16, fieldHeight = 32, keyHeight = 28, keyGap = 8, fieldInset = 10;
        constexpr juce::juce_wchar dot = 0x2022;

        void setUpLabel (juce::Label& l, juce::Font f)
        {
            l.setFont (f);
            l.setJustificationType (juce::Justification::centredLeft);
            l.setBorderSize ({});
            l.setMinimumHorizontalScale (1.0f);
        }

        // The label's text laid out at `w` px in its font, wrapping at word breaks; at least one line. Tall enough that
        // drawLabel's line count (height / font height) holds every line, so nothing ends in an ellipsis (review I1).
        int heightFor (const juce::Label& l, int w)
        {
            juce::AttributedString s;
            s.append (l.getText(), l.getFont());
            juce::TextLayout layout;
            layout.createLayout (s, (float) w);
            const auto lines = (float) juce::jmax (1, layout.getNumLines());
            return juce::jmax (lineHeight, (int) std::ceil (juce::jmax (layout.getHeight(), lines * l.getFont().getHeight())));
        }
    }

    KeyPanel::KeyPanel()
    {
        setUpLabel (intro, font (12.0f, 600));
        setUpLabel (state, font (12.0f));
        setUpLabel (where, font (11.0f));

        keyField.setMultiLine (false);
        keyField.setReturnKeyStartsNewLine (false);
        keyField.setPasswordCharacter (dot);   // the key is never drawn
        keyField.setFont (font (13.0f));
        keyField.setIndents (fieldInset, 0);
        keyField.setJustification (juce::Justification::centredLeft);
        keyField.setTitle ("API key");

        const auto saveTyped = [this]
        {
            const auto typed = keyField.getText().trim();
            keyField.clear();

            if (typed.isNotEmpty() && onSave != nullptr)
                onSave (typed);
        };

        keyField.onReturnKey = saveTyped;
        save.onClick = saveTyped;
        remove.onClick = [this] { if (onRemove != nullptr) onRemove(); };

        for (auto* c : std::initializer_list<juce::Component*> { &intro, &keyField, &save, &remove, &state, &where })
            addAndMakeVisible (c);

        setSize (width, height);
        lookAndFeelChanged();
    }

    void KeyPanel::show (const State& s)
    {
        intro.setText (s.fromEnvironment ? "Using the key in SIXTEEN_API_KEY. Save and Remove change only the saved key."
                                         : "Paste your Anthropic API key.",
                       juce::dontSendNotification);
        state.setText (s.saved, juce::dontSendNotification);
        where.setText ("Kept in " + s.where + ", readable only by your account.", juce::dontSendNotification);

        setSize (width, juce::jmax (height, contentHeight()));   // an open juce::CallOutBox follows (childBoundsChanged)
        resized();   // the lines may need new heights at the same size
    }

    int KeyPanel::contentHeight() const
    {
        const auto w = width - 2 * pad;
        return pad + heightFor (intro, w) + rowGap + fieldHeight + rowGap + heightFor (state, w) + rowGap / 2 + heightFor (where, w) + pad;
    }

    void KeyPanel::lookAndFeelChanged()
    {
        const auto& t = openui::theme::themeOf (*this);
        intro.setColour (juce::Label::textColourId, t.ink);
        state.setColour (juce::Label::textColourId, t.ink);
        where.setColour (juce::Label::textColourId, t.muted);
        keyField.applyTheme ("sk-ant-...");
    }

    void KeyPanel::paint (juce::Graphics& g)
    {
        g.fillAll (openui::theme::themeOf (*this).ground);
    }

    void KeyPanel::resized()
    {
        auto area = getLocalBounds().reduced (pad);
        const auto w = area.getWidth();
        intro.setBounds (area.removeFromTop (heightFor (intro, w)));
        area.removeFromTop (rowGap);

        auto row = area.removeFromTop (fieldHeight);
        remove.setBounds (row.removeFromRight (remove.idealWidth()).withSizeKeepingCentre (remove.idealWidth(), keyHeight));
        row.removeFromRight (keyGap);
        save.setBounds (row.removeFromRight (save.idealWidth()).withSizeKeepingCentre (save.idealWidth(), keyHeight));
        row.removeFromRight (keyGap);
        keyField.setBounds (row);

        area.removeFromTop (rowGap);
        state.setBounds (area.removeFromTop (heightFor (state, w)));
        area.removeFromTop (rowGap / 2);
        where.setBounds (area.removeFromTop (heightFor (where, w)));
    }
}
