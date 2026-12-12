#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class SixteenProcessor;

/** Milestone 0 placeholder: the charcoal ground and the wordmark from docs/mockups. */
class SixteenEditor final : public juce::AudioProcessorEditor
{
public:
    explicit SixteenEditor (SixteenProcessor&);

    void paint (juce::Graphics&) override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SixteenEditor)
};
