#pragma once

namespace dspcore
{
    /** The whole sound of Sixteen (spec 2.1, design 6.5): one AudioProcessorGraph holding the pads, three
        synths (voices then filter), eight effect slots, the master and the analysis tap, plus the effect
        target's audio input. The MIDI router and the note stages run before the graph; the nodes read their
        buffers. Level 1 (spec 2.3): every active source goes to the master; effect slots are prepared and
        unconnected. rebuildConnections() is the one point Milestone 7 drives.

        Threads: process() is the audio thread. Everything else is the message thread, except
        loadPadSampleRefs(), which a loader thread runs. */
    class Engine
    {
    public:
        /** A factory kit sound by name ("kick_deep"): the WAV file's bytes, or null data if unknown. */
        struct FactorySound { const void* data = nullptr; size_t size = 0; };
        using FactoryLookup = std::function<FactorySound (const juce::String& name)>;

        Engine (const ParamRefs& refs, bool effectTarget, FactoryLookup factory = {});
        ~Engine();

        void prepare (double sampleRate, int maxBlock);
        void releaseResources();

        /** Any block size; larger than prepared is split. 0 samples returns at once. A null playhead runs the
            sequencer on its internal clock. The effect target's non-finite input samples become 0. */
        void process (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi, const juce::AudioPlayHead* playHead) noexcept DSPCORE_NONBLOCKING;

        int latencySamples() const;

        void setActive (DeviceId, bool);
        bool isActive (DeviceId) const;

        /** Pad samples. A load through these records the pad's source for saved state. Loader thread. */
        LoadResult loadFactory (int pad, const juce::String& name);
        LoadResult loadFile (int pad, const juce::File& file);

        /** Records a pad's source without loading it (loadPadSampleRefs() loads it). */
        void setPadSampleRef (int pad, const PadSampleRef&);
        PadSampleRef padSampleRef (int pad) const;

        /** Loads every recorded source and empties pads with none; never records a source. Loader thread;
            serialise it with the other loads. Returns one line per pad that failed ("pad 3: unreadable"); a
            failed pad keeps its reference for the next save. */
        juce::StringArray loadPadSampleRefs();

        SampleStore& samples() noexcept { return store; }
        AnalysisTap& analysis() noexcept { return tap; }
        Sequencer& sequencer() noexcept;

        /** Message thread. Sets fx{slot+1}_type (slot 0-7) and that kind's p1-p6 and mix defaults together,
            each with a change gesture. The only place per-type defaults are written: a change of the type
            parameter alone (host automation, a generic editor) leaves p1-p6 as they are. False, and nothing
            changed, for a bad slot or a type with no kind. */
        bool setEffectType (int slot, int type);

        /** The `Sixteen` tree without Params (the processor adds them). */
        juce::ValueTree saveState() const;

        /** Rack, patterns and pad sources from a saved tree. Pad samples load with loadPadSampleRefs(). */
        void restoreState (const juce::ValueTree&);

        /** Rewires the graph from the active set (level 1). The master is always active; the input only in the
            effect target. */
        void rebuildConnections();

    private:
        struct Nodes;

        void buildGraph();
        LoadResult loadRef (int pad, const PadSampleRef&);
        using Position = juce::Optional<juce::AudioPlayHead::PositionInfo>;

        void processChunk (juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi, int start, int length,
                           const Position& position) noexcept DSPCORE_NONBLOCKING;
        void followPlayHead (const Position& position, int offset) noexcept DSPCORE_NONBLOCKING;
        void clearNonFinite (juce::AudioBuffer<float>& audio) noexcept DSPCORE_NONBLOCKING;

        const ParamRefs refs;
        const bool effectTarget;
        const FactoryLookup factory;

        SampleStore store;
        AnalysisTap tap;
        MidiRouter router;
        std::array<NoteStage, numSynths> notes;
        juce::MidiBuffer graphMidi;   // the graph's own MIDI: unused, nothing is connected to it

        std::unique_ptr<Nodes> nodes;
        juce::AudioProcessorGraph graph;

        std::array<std::atomic<bool>, numDeviceIds> active {};
        mutable juce::CriticalSection sourceLock;   // message and loader threads only
        std::array<PadSampleRef, numPads> sources {};

        double fs = 0.0;
        int blockCapacity = 0;
        std::atomic<bool> prepared { false };
    };
}
