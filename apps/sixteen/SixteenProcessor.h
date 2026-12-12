#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

/** Sixteen's audio processor. Milestone 0: outputs silence and saves an empty state.
    The same class is built as the instrument (JucePlugin_IsSynth == 1) and the effect. */
class SixteenProcessor final : public juce::AudioProcessor
{
public:
    SixteenProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return JucePlugin_IsSynth != 0; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static inline const juce::Identifier stateType { "Sixteen" };

private:
    static BusesProperties makeBuses();

    juce::ValueTree state { stateType };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SixteenProcessor)
};
