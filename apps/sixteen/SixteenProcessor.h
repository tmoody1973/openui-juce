#pragma once

#include <dsp_core/dsp_core.h>
#include <juce_audio_processors/juce_audio_processors.h>

/** Sixteen's audio processor: owns the dsp_core engine and plays it from MIDI with no generated UI.
    The same class is built as the instrument (JucePlugin_IsSynth == 1) and the effect. */
class SixteenProcessor final : public juce::AudioProcessor,
                               private juce::Timer
{
public:
    SixteenProcessor();
    ~SixteenProcessor() override;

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

    dspcore::Engine& getEngine() noexcept { return engine; }

private:
    static BusesProperties makeBuses();
    static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout (dspcore::ParamRefs& refsOut);

    void timerCallback() override;
    void loadKitReferences();
    void loadPadsInBackground();

    dspcore::ParamRefs params {};   // declared before apvts: makeLayout fills it while apvts is built
    juce::AudioProcessorValueTreeState apvts;
    dspcore::Engine engine;
    juce::ThreadPool loader { juce::ThreadPoolOptions{}.withThreadName ("Sixteen loader").withNumberOfThreads (1) };   // after engine: destroyed first

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SixteenProcessor)
};
