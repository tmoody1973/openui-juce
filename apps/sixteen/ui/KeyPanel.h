#pragma once

#include "Look.h"
#include "RequestBar.h"

#include <functional>

namespace sixteen::ui
{
    /** What the strip's Key key opens in a juce::CallOutBox: one line saying what to do, a field that never shows the key
        (password dots), Save and Remove, the saved key's state ("Key saved (ends in ab12)", never the key) and where the
        file is kept. It only shows what it is told; the editor saves, removes and turns Live on or off. Message thread only. */
    class KeyPanel final : public juce::Component
    {
    public:
        static constexpr int width = 380, height = 150;   // height is the least: show() grows it so every line is whole

        struct State
        {
            bool fromEnvironment = false;   // SIXTEEN_API_KEY is set: it is the key in use, whatever is saved
            juce::String saved;             // KeyStore::describe's words
            juce::String where;             // the file's path, as the person reads it
        };

        KeyPanel();

        void show (const State&);

        /** Save with the field's text (only when it holds more than white space); the field is cleared afterwards. */
        std::function<void (const juce::String& key)> onSave;
        std::function<void()> onRemove;

        RequestField& field()           { return keyField; }
        juce::Button& saveKey()         { return save; }
        juce::Button& removeKey()       { return remove; }
        juce::String introText() const  { return intro.getText(); }
        juce::String stateText() const  { return state.getText(); }
        juce::String whereText() const  { return where.getText(); }
        const juce::Label& introLabel() const  { return intro; }
        const juce::Label& stateLabel() const  { return state; }
        const juce::Label& whereLabel() const  { return where; }

        void paint (juce::Graphics&) override;
        void resized() override;
        void lookAndFeelChanged() override;

    private:
        int contentHeight() const;

        juce::Label intro, state, where;
        RequestField keyField;
        Key save { "Save", font (12.0f, 600), juce::Justification::centred, 12, Key::Style::primary },
            remove { "Remove", font (12.0f, 600), juce::Justification::centred, 12 };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeyPanel)
    };
}
