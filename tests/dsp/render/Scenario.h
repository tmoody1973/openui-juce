#pragma once

#include <dsp_core/dsp_core.h>

namespace dspcore
{
    /** Services a device may need beyond its parameters. Later tasks add fields. */
    struct DeviceServices
    {
        class SampleStore* samples = nullptr;
        double bpm = 92.0;
        std::vector<std::pair<juce::String, juce::String>> padFiles;   // "engine": loaded into the engine's own store
        juce::StringArray active;                                      // "engine": the active devices, when given
    };

    struct ParamChange { int sample = 0; juce::String id; double value = 0.0; };
    struct SampleSwap { int sample = 0; int pad = 1; juce::String path; };   // load a sample at the block holding `sample`
    struct MidiEvent { int sample = 0; int channel = 1; int note = 36; int velocity = 127; bool on = true; };

    /** A parsed scenario file (see tests/dsp/README.md). */
    struct Scenario
    {
        double sampleRate = 48000.0;
        std::vector<int> blockSizes { 512 };
        int lengthSamples = 0;
        juce::String device;
        int deviceIndex = 1;
        std::vector<std::pair<juce::String, double>> params;
        std::vector<ParamChange> paramChanges;
        std::vector<MidiEvent> midi;
        std::vector<std::pair<juce::String, juce::String>> samples;
        std::vector<SampleSwap> swaps;   // loads between blocks, as a loader thread would publish mid-stream (1-based pad)
        juce::String input, output, report;
        juce::StringArray active;
        double hostBpm = 92.0, hostPpqStart = 0.0;
        bool hostClock = false, hostPlaying = false;   // hostClock: the test host supplies ppq and BPM per block
        std::vector<std::pair<int, std::vector<int>>> patterns;   // "patterns": {"<1-based pad>": [velocity per step]}
        int outputFrom = 0;
        int maxBlock = 0;     // prepare() block size; 0 = the largest of blockSizes (larger blocks test chunking)   // write the output WAV from this sample on (long renders, e.g. Q3)
        bool cap = false;   // the 26 s sample limit (spec 5); "samples" keys are 1-based pad numbers
    };

    /** A device whose meters the CLI reads after every block (as the UI timer would) and writes into the
        report's "meters" object. */
    struct ScenarioMeterSource
    {
        virtual ~ScenarioMeterSource() = default;
        virtual void readMeters() = 0;
        virtual juce::var meters() const = 0;
    };

    /** Throws std::runtime_error on a malformed scenario (CLI only, never the audio path). */
    Scenario parseScenario (const juce::File& file);

    /** The registration point: add one `if (kind == ...)` per device kind. Null when unknown. */
    std::unique_ptr<Device> makeDevice (const juce::String& kind, int index, const ParamRefs&, DeviceServices&);
}
