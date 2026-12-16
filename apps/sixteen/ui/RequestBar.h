#pragma once

#include "Look.h"

#include <functional>

namespace sixteen::ui
{
    /** The 64 px bar along the bottom (docs/mockups/light/1-empty.html `.ask`): the `ASK` label, the one request field and
        the Build key. Enter or Build asks `onBuild` with the field's text; Escape in the field asks `onCancel`. Both arrive
        as posted messages (a TextEditor's return and escape, a button's click), never inside a reconcile pass. */
    class RequestBar final : public juce::Component
    {
    public:
        static constexpr int height = 64;
        static constexpr auto placeholder = "Give me sixteen pads with a drum kit";

        RequestBar();

        std::function<void (const juce::String& request)> onBuild;
        std::function<void()> onCancel;

        juce::TextEditor& field()   { return request; }
        juce::Button& buildKey()    { return build; }

        void paint (juce::Graphics&) override;
        void resized() override;
        void lookAndFeelChanged() override;

    private:
        void askToBuild();

        juce::TextEditor request;
        Key build { "Build", font (14.0f, 600), juce::Justification::centred, 16, Key::Style::primary };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RequestBar)
    };
}
