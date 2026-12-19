#pragma once

namespace dspcore
{
    /** One graph node (spec 2.1): an AudioProcessor around a Device. MIDI does not travel through the graph;
        the node reads its events from a buffer the engine fills before the graph runs (the router's output for
        the pads, a note stage's for a synth), or none.

        Rack level 2 (spec 4): the node owns the device's switching gain. fadeTo() fades it on or off (device added,
        removed; the master's dip around a rewiring), and a source's `{dev}_bypass` fades it to silence while the
        voices keep running. Both are raised cosine (Amendment 11). The gain is applied to the output, or for the
        master to the input, so a dip also empties the limiter's lookahead before the graph is rewired. A synth's
        voice stage uses `tap`: outputs 0-1 go on to its filter untouched (the filter node fades the main path) and
        outputs 2-3 are the faded pre-filter tap, so each path is faded exactly once. */
    class DeviceNode final : public juce::AudioProcessor
    {
    public:
        enum class FadeAt { output, input, tap };

        /** `midi` and `bypass` may be null. The device, the buffer and the parameter must outlive the node. */
        DeviceNode (Device& device, int numInputs, int numOutputs, const juce::MidiBuffer* midi, const juce::String& name,
                    const juce::AudioParameterBool* bypass = nullptr, FadeAt where = FadeAt::output);

        /** Not the audio thread. The gain goes to 1 (on) or 0 over `seconds`, from the next block; 0 seconds
            snaps. silent() follows the audio thread, except that a snap sets it at once. */
        void fadeTo (bool on, double seconds) noexcept;
        bool fadingOn() const noexcept { return (wanted.load() & 1) != 0; }

        /** The gain has settled at 0 for a whole block; for an input fade, also for the device's latency since. */
        bool silent() const noexcept { return quiet.load(); }

        /** Message thread, before the graph rebuilds: report the device's current latency to the graph. */
        void refreshLatency() { setLatencySamples (device.latencySamples()); }   // juce_AudioProcessor.h:853
        bool latencyStale() const noexcept { return device.latencySamples() != getLatencySamples(); }

        /** Any thread: the device is reset at the top of the next block (spec 4: a removed device, once disconnected). */
        void requestReset() noexcept { resetWanted.store (true); }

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
        void follow() noexcept DSPCORE_NONBLOCKING;
        int applyGain (juce::AudioBuffer<float>& audio, int firstChannel) noexcept DSPCORE_NONBLOCKING;
        void publishQuiet (bool settledAtStart, int silentAtEnd) noexcept DSPCORE_NONBLOCKING;

        Device& device;
        const juce::MidiBuffer* midi;
        const juce::MidiBuffer none;
        const juce::String name;
        const juce::AudioParameterBool* const bypass;
        const FadeAt fadeAt;

        // serial << 32 | microseconds << 1 | on. A new serial is a new request, so a snap overrides a fade to the same end.
        std::atomic<juce::uint64> wanted { 1 };
        std::atomic<juce::uint32> serial { 0 };
        std::atomic<bool> quiet { false }, resetWanted { false };
        juce::uint32 followed = 0;   // audio thread from here on
        Fade gain, bypassGain;
        int silentRun = 0, bypassSamples = 0, inputLatency = 0;
        double fs = 48000.0;
    };
}
