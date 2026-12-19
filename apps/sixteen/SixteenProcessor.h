#pragma once

#include "LoudnessHost.h"
#include "RackHost.h"
#include "SampleHost.h"

#include <array>
#include <dsp_core/dsp_core.h>
#include <juce_audio_processors/juce_audio_processors.h>

/** Sixteen's audio processor: owns the dsp_core engine and plays it from MIDI with no generated UI.
    The same class is built as the instrument (JucePlugin_IsSynth == 1) and the effect. */
class SixteenProcessor final : public juce::AudioProcessor,
                               private juce::Timer
{
public:
    SixteenProcessor();

    /** A processor whose factory sounds come from `lookup` instead of the embedded kit (tests, with their own signals). */
    explicit SixteenProcessor (dspcore::Engine::FactoryLookup lookup);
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

    /** Message thread: the set_pattern tool's write. `pad` is 1 to 16 (the engine's is 0 to 15); the 16 velocities
        (0 = off) fill steps 1 to 16 of the engine's 64-step pattern and the rest are off. False for a bad pad. */
    bool setToolPattern (int pad, const std::array<int, 16>& velocities);
    juce::AudioProcessorValueTreeState& parameters() noexcept { return apvts; }

    /** The `load_sample` tool's host: `load` decodes a library sample on the loader thread, swaps it into the pad by pointer
        exchange (the sample store's own rule) and answers on the message thread; `secondsLeft` is the store's. */
    sixteen::SampleHost toolSampleHost();

    /** The rack tools' host (list_devices, list_parameters, add_device): reads the engine's active set and the parameters. */
    sixteen::RackHost toolRackHost();

    /** The `capture_loudness` tool's host (message thread): integrated loudness and max true peak from the analysis tap's capture, and
        the loudness history the analysis drain keeps (seconds since this processor was made; in memory for the session, not saved). */
    sixteen::LoudnessHost toolLoudnessHost();

    /** Message thread. What a Device component does to the rack. `kind` is "pads", "synth" or "effect", `slot` counts from 1.
        Switching an inactive slot on places it after the last active device (`{device}_position`, with a gesture); switching it
        off only deactivates it (the engine fades it). A bad kind or slot does nothing. */
    void setDeviceActive (const juce::String& kind, int slot, bool on);

    /** Message thread. Decision 023: a Device's starting values for its own parameters, keyed by the name after the device prefix
        ("attack" for synth 2 is `synth2_attack`), in the parameter's own units, clamped to its range; a choice by its text.
        Applied only at the device's first placement (never placed before, whether or not the engine has it on already: a remount, a re-parse and a
        restored project never re-apply), each value as one complete gesture. Returns the keys it could not use (no such
        parameter, a value of the wrong kind, an unknown choice), checked every time. */
    juce::StringArray applyStartingSettings (const juce::String& kind, int slot, const juce::var& settings);

    /** Message thread. Controller rulings on S9: the settings keys that are spoken edits, `position` (moveDevice), `input` (an
        effect's fx{n}_input, a choice name) and `bypass` (a bool, `{device}_bypass`), applied when the device's Device first
        mounts and again once after each new reply that wrote its statement (replyWroteDevices), whatever the values. A re-parse,
        a reply that leaves the Device alone, and a reopened project or window never re-apply, so a person's header click stands
        until the model writes the Device again. Each write is a gesture. Returns the spoken-edit keys it could not use. */
    juce::StringArray applySettingChanges (const juce::String& kind, int slot, const juce::var& settings);

    /** Message thread. A new reply starts: a model response, or a replay started anew (RequestController::begin; never a restore). */
    void beginReply();

    /** Message thread. The reply that began last wrote `replyText`: every `Device("kind", slot` in it is marked written by it, so
        its Device re-applies its spoken edits once the reply has ended. RequestController calls it before it ends the panel. */
    void replyWroteDevices (const juce::String& replyText);

    /** The settings keys applySettingChanges handles; applyStartingSettings leaves them alone. */
    static bool isSpokenEditKey (const juce::String& key)  { return key == "position" || key == "input" || key == "bypass"; }

    /** Message thread. Sets effect slot 1-8's type by name ("EQ", "Delay", ... any case) through Engine::setEffectType. False for
        an unknown name or slot. */
    bool setDeviceEffectType (int slot, const juce::String& type);

    /** The device's `{device}_position`, 0 for a bad kind or slot. */
    int devicePosition (const juce::String& kind, int slot) const;

    /** Message thread. S9 (spec 2.4, design 5a): moves an active device to `position`, clamped to 1 .. the number of active
        devices; the active devices are numbered 1 up in their new order, each changed position written as one gesture (so the
        devices between shift one place). With `input` (an effect only) also sets `fx{n}_input` to that choice name. Answers the
        new position; 0 for a bad kind or slot, an inactive device, or an unknown input (then nothing changes). */
    int moveDevice (const juce::String& kind, int slot, int position, const juce::String& input = {});

    /** Message thread. S9: the header's Remove key. Switches an active device off (the engine's 20 ms fade, spec 4), marks it
        removed, and moves the active devices after it up one place. The mark is saved with the project, keeps a Device that
        still names the slot from switching it on, and is cleared when that Device leaves (setDeviceActive off) or the slot is
        switched on. False for a bad kind or slot, or an inactive device. */
    bool removeDevice (const juce::String& kind, int slot);

    /** True while the device is marked removed (see removeDevice). Any thread. */
    bool isDeviceRemoved (const juce::String& kind, int slot) const;

    /** Decision 024: what effect slot 1-8 hears in the routing the engine applied. Message thread. */
    sixteen::EffectSource effectSource (int slot) const;

    /** Decision 024: why `fx{n}_p{k}` does nothing under its slot's current type ("A compressor uses five settings; this one does
        nothing."); empty for a used setting or any other ID. Any thread but the audio thread. */
    juce::String unusedReason (const juce::String& parameterId) const;

    /** Test seam: runs on the loader thread after an audition job's staleness check and before its decode, so a test can land
        a stop in exactly that gap. Set before any audition; null in the product. */
    std::function<void()> auditionTestHook;

    /** Seconds of sample loaded now (0.1 s resolution is the editor's: this is exact), for `$pads_seconds_used`. Any thread. */
    double sampleSecondsUsed()  { return engine.samples().secondsUsed(); }

    /** Message thread: the readout from the most recent drain. Until the first drain nothing is measured:
        integrated, momentary and short-term are -inf, peak and RMS -200 dB. */
    dspcore::AnalysisReadout latestReadout() const { return latest; }

    /** The scope's length: the last this many mono output samples are kept from each drain (the tap holds up to 2048). */
    static constexpr int scopeSamples = 512;

    /** Message thread: the last `n` mono output samples, oldest first, as of the most recent drain (all zero until the first
        drain and for any `n` past `scopeSamples`, which are padded in front). Reads the copy the drain made, never the audio thread. */
    void copyScope (float* dest, int n) const;

    /** Message thread: runs the same drain the 30 Hz timer runs. */
    void drainAnalysisForTesting() { drainAnalysis(); }

    /** The current panel as a stored message (its OpenUI Lang reply plus context), saved as the `source` of the saved
        state's `Panel` node so a project reopens with its interface. It holds the last COMPLETED panel: after a cancel or
        an error the screen may show a partial new panel while this keeps the previous one. Message thread and the host's
        save thread; never the audio thread. */
    void setPanelSource (const juce::String&);
    juce::String panelSource() const;

    /** How many times the host has restored saved state (setStateInformation). An open editor compares it with the count it
        last saw and redraws its panel from panelSource() when it moved. Any thread. */
    int hostRestoreCount() const noexcept  { return hostRestores.load(); }

private:
    static BusesProperties makeBuses();
    static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout (dspcore::ParamRefs& refsOut);

    void timerCallback() override;
    void reportLatency();
    void drainAnalysis();
    void applyPadsCap();
    void loadKitReferences();
    void loadPadsInBackground();

    dspcore::ParamRefs params {};   // declared before apvts: makeLayout fills it while apvts is built
    juce::AudioProcessorValueTreeState apvts;
    dspcore::Engine engine;
    std::atomic<float>* padsCapRaw = nullptr;   // apvts raw value of pads_cap; read on the message thread only
    std::atomic<bool> tapPrepared { false };    // the tap is only read between prepareToPlay and releaseResources
    int appliedPadsCap = -1;                    // last value sent to the sample store; -1 = not yet
    std::atomic<int> hostRestores { 0 };
    dspcore::savedstate::DeviceFlags removed {};   // devices a header's remove key took off (S9); saved with the project
    std::array<std::atomic<bool>, dspcore::numDeviceIds> placed {};   // devices a panel has placed: they keep their rack position and never get starting settings again; saved with the project (a host may restore on any thread)
    juce::CriticalSection panelLock;            // guards panelText; never taken on the audio thread
    juce::String panelText;
    dspcore::savedstate::DeviceFlags editsApplied {};   // a Device has applied its spoken edits (first mount done); saved with the project
    std::array<std::atomic<int>, dspcore::numDeviceIds> writtenIn {}, appliedIn {};   // reply numbers: the last reply that wrote the Device, the one it last applied for
    std::atomic<int> replyNumber { 0 };
    dspcore::AnalysisReadout latest = [] { dspcore::AnalysisReadout r; r.peakDb = { -200.0, -200.0 }; r.rmsDb = r.peakDb;
                                           r.momentary = r.shortTerm = r.integrated = -std::numeric_limits<double>::infinity();
                                           return r; }();
    std::array<float, scopeSamples> scope {};   // the tap's scope as of the last drain (message thread only)
    dspcore::LoudnessHistory loudnessHistory;   // short-term loudness after each drain (message thread only)
    const double createdMs = juce::Time::getMillisecondCounterHiRes();
    std::atomic<int> auditionRequest { 0 };   // bumped on the message thread by every audition and stop; the loader job compares it
    juce::ThreadPool loader { juce::ThreadPoolOptions{}.withThreadName ("Sixteen loader").withNumberOfThreads (1) };   // after engine: destroyed first

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SixteenProcessor)
};
