#pragma once

#include "Look.h"

#include <functional>

namespace sixteen::ui
{
    /** The 64 px bar along the bottom (docs/mockups/light/1-empty.html `.ask`): the `ASK` label, the one request field and
        the Build key. Enter or Build asks `onBuild` with the field's text; Escape in the field asks `onCancel`. Both arrive
        as posted messages (a TextEditor's return and escape, a button's click), never inside a reconcile pass. */
    /** The request field drawn as the mockup's `.ask input` (ruling R15): `field` fill, 3 px corners, a 1 px `hairline`
        border, 1.5 px `accent` while focused. The request field and the Key call-out's field; every other TextEditor keeps the theme's own look. */
    class RequestField final : public juce::TextEditor
    {
    public:
        struct Outline { juce::Colour colour; float thickness, radius; };

        /** The border as drawn, focused or not, from the theme tokens. */
        Outline outline (bool focused) const;

        /** Text, caret and selection colours from the tokens, `placeholder` in `hint`; the look and feel's own fill and border
            made transparent (paint draws them). Call from the owner's lookAndFeelChanged. */
        void applyTheme (const juce::String& placeholder);

        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
    };

    class RequestBar final : public juce::Component
    {
    public:
        static constexpr int height = 64;
        static constexpr auto placeholder = "Give me sixteen pads with a drum kit";

        RequestBar();

        std::function<void (const juce::String& request)> onBuild;
        std::function<void()> onCancel;

        RequestField& field()       { return request; }
        Key& buildKey()             { return build; }

        void paint (juce::Graphics&) override;
        void resized() override;
        void lookAndFeelChanged() override;

    private:
        void askToBuild();

        RequestField request;
        Key build { "Build", font (14.0f, 600), juce::Justification::centred, 16, Key::Style::primary };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RequestBar)
    };
}
