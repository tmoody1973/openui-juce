#pragma once

namespace dspcore
{
    /** One graph node (spec 2.1): an AudioProcessor around a Device. MIDI does not travel through the graph;
        the node reads its events from a buffer the engine fills before the graph runs (the router's output for
        the pads, a note stage's for a synth), or none. */
    class DeviceNode final : public juce::AudioProcessor
    {
    public:
        /** `midi` may be null (no MIDI). The device and the buffer must outlive the node. */
        DeviceNode (Device& device, int numInputs, int numOutputs, const juce::MidiBuffer* midi, const juce::String& name);

        void prepareToPlay (double sampleRate, int maxBlock) override;
        void releaseResources() override {}
        void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer&) noexcept DSPCORE_NONBLOCKING override;
        using juce::AudioProcessor::processBlock;

        const juce::String getName() const override { return name; }
        double getTailLengthSeconds() const override { return 0.0; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        bool hasEditor() const override { return false; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override {}
        void setStateInformation (const void*, int) override {}

    private:
        static BusesProperties makeBuses (int ins, int outs);
        void render (juce::AudioBuffer<float>& audio) noexcept DSPCORE_NONBLOCKING;

        Device& device;
        const juce::MidiBuffer* midi;
        const juce::MidiBuffer none;
        const juce::String name;
    };
}
