#pragma once

#include "PadKeys.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>

class SixteenProcessor;

/** Milestone 0 placeholder: the charcoal ground and the wordmark from docs/mockups.
    In the Standalone app the laptop keys play the pads (see PadKeys.h). */
class SixteenEditor final : public juce::AudioProcessorEditor
{
public:
    /** The outside world the key handling talks to. Production fills it in; tests replace each part, because real
        keyboard focus and the wrapper type need an on-screen window and a plugin wrapper. */
    struct Seams
    {
        bool padKeysActive = false;                        // production: the wrapper is the Standalone app
        std::function<bool()> textFieldHasFocus;           // production: a juce::TextEditor holds keyboard focus
        sixteen::PadKeys::Post post;                       // production: Engine::postNote
    };

    explicit SixteenEditor (SixteenProcessor&);
    SixteenEditor (SixteenProcessor&, Seams);
    ~SixteenEditor() override;

    void paint (juce::Graphics&) override;

    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;
    void focusLost (FocusChangeType) override;
    void parentHierarchyChanged() override;
    void visibilityChanged() override;

private:
    static Seams productionSeams (SixteenProcessor&);
    bool padKeysCanHandleKeys() const;
    void grabFocusIfShown();

    Seams seams;
    std::unique_ptr<sixteen::PadKeys> padKeys;   // null unless padKeysActive

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SixteenEditor)
};
