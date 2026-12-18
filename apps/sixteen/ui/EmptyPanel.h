#pragma once

#include "Look.h"

#include <functional>

namespace sixteen::ui
{
    /** What the panel area shows before any program arrives (docs/mockups/light/1-empty.html): a dashed outline, `PANEL
        EMPTY`, the headline, the body text and one suggestion key. The key asks `onSuggestion` with the request it stands
        for; the editor fills the field with it and builds. */
    class EmptyPanel final : public juce::Component
    {
    public:
        static constexpr auto headline = "Ask for an instrument.";
        static constexpr auto body = "The panel is empty until you ask. Controls appear as the answer streams in, and each one "
                                     "plays as soon as it lands.";
        static constexpr auto suggestionLabel = "Sixteen pads with a drum kit";
        static constexpr auto suggestionRequest = "Give me sixteen pads with a drum kit";   // what a recording answers

        EmptyPanel();

        std::function<void (const juce::String& request)> onSuggestion;

        juce::Button& suggestionKey()  { return suggestion; }

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        juce::Rectangle<int> column() const;

        Key suggestion { suggestionLabel, font (14.0f, 500), juce::Justification::centredLeft, 14 };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EmptyPanel)
    };
}
