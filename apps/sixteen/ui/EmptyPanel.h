#pragma once

#include "Look.h"

#include <functional>
#include <vector>

namespace sixteen::ui
{
    /** What the panel area shows before any program arrives (docs/mockups/light/1-empty.html): a dashed outline, `PANEL
        EMPTY`, the headline, the body text and a block of suggestion keys, two to a row with 2 px gaps, one
        per request given to `setSuggestions`. A key asks `onSuggestion` with its request; the editor fills the field with it
        and builds. */
    class EmptyPanel final : public juce::Component
    {
    public:
        static constexpr auto headline = "Ask for an instrument.";
        static constexpr auto body = "The panel is empty until you ask. Controls appear as the answer streams in, and each one "
                                     "plays as soon as it lands.";
        EmptyPanel();

        std::function<void (const juce::String& request)> onSuggestion;

        /** One key per request, labelled with it word for word (Replay matches the exact wording). Replaces any earlier keys. */
        void setSuggestions (const std::vector<juce::String>& requests);

        const juce::OwnedArray<Key>& suggestionKeys() const  { return keys; }

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        juce::Rectangle<int> column() const;
        int blockHeight() const;

        juce::OwnedArray<Key> keys;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EmptyPanel)
    };
}
