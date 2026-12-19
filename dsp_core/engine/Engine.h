#pragma once

namespace dspcore
{
    /** The whole sound of Sixteen (spec 2.1, design 6.5): one AudioProcessorGraph holding the pads, three
        synths (voices then filter), eight effect slots, the master and the analysis tap, plus the effect
        target's audio input. The MIDI router and the note stages run before the graph; the nodes read their
        buffers. Level 2 (spec 2.4): rebuildConnections() wires the rack from `{dev}_position`, `fx{n}_input` and the
        active set; switching fades per spec 4 (DeviceNode).

        Threads: process() is the audio thread and takes no lock. The other calls may come from any other thread
        (a host calls setStateInformation and prepareToPlay where it likes): every one that changes or reads the
        rack, the patterns, the effect types or the pad sources holds writerLock(), so they are serialised. The
        graph itself is only changed on the message thread: a rewiring asked for anywhere else is posted there
        (rebuildConnections). Sample decoding (loadFactory, loadFile, loadPadSampleRefs) runs on a loader thread
        outside the lock, so a long decode never stalls the message thread; only recording a source takes it. */
    class Engine
    {
    public:
        /** A factory sound by name ("kick_deep", "loop_swung_90"): the WAV file's bytes, or null data if unknown.
            `loop` marks a library loop: it can be auditioned but never loaded onto a pad. */
        struct FactorySound { const void* data = nullptr; size_t size = 0; bool loop = false; };
        using FactoryLookup = std::function<FactorySound (const juce::String& name)>;

        Engine (const ParamRefs& refs, bool effectTarget, FactoryLookup factory = {});
        ~Engine();

        void prepare (double sampleRate, int maxBlock);
        void releaseResources();

        /** Any block size; larger than prepared is split. 0 samples returns at once. A null playhead runs the
            sequencer on its internal clock. The effect target's non-finite input samples become 0. A 1-channel
            buffer is the effect target's mono layout (spec 1): channel 0 feeds both graph channels, and channel 0
            gets (L+R)/2 back. */
        void process (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi, const juce::AudioPlayHead* playHead) noexcept DSPCORE_NONBLOCKING;

        int latencySamples() const;

        /** Notes the engine did not get from the host (laptop keys, the model's trigger_pad). Velocity 1-127 is a
            note-on, 0 a note-off, on MIDI channel 1-16 (default 1; synths 1 to 3 play on channels 2 to 4,
            spec 2.2: the on-screen keyboard): routed exactly like an incoming event on that channel at sample 0 of the next block. ONE producer thread only, the message thread (the queue has a single writer). Never
            allocates or blocks. False when the note is out of range (not counted) or the inbox is full (the newest
            is dropped and counted in droppedNotes()). */
        bool postNote (int note, int velocity, int channel = 1) noexcept;
        int droppedNotes() const noexcept { return dropped.load(); }

        /** The total number of posted note events the inbox holds between two blocks. */
        static constexpr int noteInboxCapacity = 256;

        void setActive (DeviceId, bool);
        bool isActive (DeviceId) const;

        /** Pad samples. A load through these records the pad's source for saved state. Loader thread. */
        LoadResult loadFactory (int pad, const juce::String& name);
        LoadResult loadFile (int pad, const juce::File& file);

        /** The preview player (Amendment 15): plays one library sample (kit or loop) once, at the file's own pitch
            and level, through the master. audition() decodes on the CALLING thread while holding the sample store's
            load lock, so it must be called from the loader thread, never the message or audio thread: a long loop
            would stall the UI, and would block a concurrent pad load (loadFactory/loadFile) for the whole decode.
            It then hands the buffer to the audio
            thread by pointer exchange; it fades out what is playing and starts the new one. False, and nothing
            changed, for an unknown name or an unreadable sound. It counts toward nothing: not the 26 s limit, not
            saved state, not MIDI. */
        bool audition (const juce::String& libraryName);

        /** Message thread. Fades the preview out and stops it. */
        void stopAudition();

        /** Any thread. True from the first audio block that starts a preview until it ends or fades out. */
        bool isAuditioning() const noexcept;

        /** Length of a library sample (kit or loop) in seconds from its file header; 0 if unknown. Any thread. */
        double auditionSeconds (const juce::String& libraryName) const;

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

        /** Pad 0 to 15: how many times its voice has started (sequencer, MIDI or posted note); only grows. Any thread. */
        std::uint32_t padHitCount (int pad) const noexcept;

        /** A pad's pattern (set_pattern), under writerLock(). False for a bad pad. sequencer().setPattern() has a
            single writer; use this wherever another writer might run. */
        bool setPattern (int pad, const Sequencer::Pattern&);

        /** Message thread. Sets fx{slot+1}_type (slot 0-7) and that kind's p1-p6 and mix defaults together,
            each with a change gesture. The only place per-type defaults are written: a change of the type
            parameter alone (host automation, a generic editor) leaves p1-p6 as they are. False, and nothing
            changed, for a bad slot or a type with no kind. */
        bool setEffectType (int slot, int type);

        /** The `Sixteen` tree without Params (the processor adds them). */
        juce::ValueTree saveState() const;

        /** Rack, patterns and pad sources from a saved tree. Pad samples load with loadPadSampleRefs(). */
        void restoreState (const juce::ValueTree&);

        /** Rack level 2 (spec 2.4): derives the connections from the active set, `{dev}_position` and `fx{n}_input`
            (Auto = the nearest device above; equal positions order by device index; two effects on one input: the
            lower position wins, the other gets silence; an input that would make a loop is refused with silence).
            `{dev}_bypass` changes no connection: a source fades to silence in its node, an effect crossfades to dry.
            Message thread; from any other thread it is posted there. Cheap when nothing changed, so a host polls it.
            Before prepare (no audio) it rewires at once with no fades. After prepare it switches per spec 4: an added
            device is connected silent and fades in over 20 ms; a removed one fades out over 20 ms and is disconnected
            on a later call once silent; any other change (a move, an input, a slot's latency) dips the master 10 ms
            out, rewires on a later call once the dip is silent, then 10 ms in. While a switch is in flight a 5 ms
            timer calls it again; a caller with no message loop (tests, the render CLI) calls it after each block. */
        void rebuildConnections();

        /** One line per refusal in the routing now applied ("Fx 3 and Fx 5 both take Synth 1; Fx 5 gets silence.").
            Any thread but the audio thread. */
        juce::StringArray routingDiagnostics() const;

        /** What effect slot 0-7 hears in the routing now applied (decision 024): `source` is its input's fx{n}_input choice name
            ("Pads", "Synth 2", "Synth 1 pre-filter", "Fx 3", "Input"); when it gets silence, `source` is empty and `silence` is
            its line of routingDiagnostics(). Both empty for an effect not in the routing, or a bad slot. Any thread but the audio thread. */
        struct Heard { juce::String source, silence; };
        Heard effectHears (int slot) const;

        /** Message thread, at the end of each rebuild of the graph's connections (its latency is current then).
            The processor points it at its latency report. Set it before the engine is shared. */
        std::function<void()> onRebuilt;

        /** Serialises every non-audio writer and saveState() (see the class comment). Recursive; never taken on
            the audio thread. The processor holds it across its own parameter restore so a whole setStateInformation
            is one step. */
        const juce::CriticalSection& writerLock() const noexcept { return writers; }

    private:
        struct Nodes;

        void buildGraph();

        // Node uid pairs and the source's first channel (a synth's pre-filter tap is its voice node's 2-3); two channels each.
        using Edges = std::vector<std::tuple<juce::uint32, juce::uint32, int>>;
        struct Plan { Edges edges; juce::StringArray diagnostics; std::array<Heard, numFx> heard; };
        using DeviceSet = std::array<bool, numDeviceIds>;

        Plan planRouting (const DeviceSet& wired) const;
        void applyPlan (const Plan&);
        void rewireNow (bool force);
        bool needsDip (const Edges& next) const;
        std::vector<DeviceNode*> nodesOf (DeviceId) const;
        bool quiet (DeviceId) const;
        int positionOf (DeviceId) const;
        LoadResult loadRef (int pad, const PadSampleRef&);
        using Position = juce::Optional<juce::AudioPlayHead::PositionInfo>;

        void drainInbox() noexcept DSPCORE_NONBLOCKING;
        void processChunk (juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi, int start, int length,
                           const Position& position) noexcept DSPCORE_NONBLOCKING;
        void followPlayHead (const Position& position, int offset) noexcept DSPCORE_NONBLOCKING;
        void clearNonFinite (juce::AudioBuffer<float>& audio) noexcept DSPCORE_NONBLOCKING;
        void monoIn (const juce::AudioBuffer<float>& audio, int start, int length) noexcept DSPCORE_NONBLOCKING;
        void monoOut (juce::AudioBuffer<float>& audio, int start, int length) noexcept DSPCORE_NONBLOCKING;

        /** Posts rebuildConnections() to the message thread; Settle calls it every 5 ms while a switch is in flight. */
        struct Rewire final : juce::AsyncUpdater
        {
            explicit Rewire (Engine& e) : engine (e) {}
            void handleAsyncUpdate() override { engine.rebuildConnections(); }
            Engine& engine;
        };

        struct Settle final : juce::Timer
        {
            explicit Settle (Engine& e) : engine (e) {}
            void timerCallback() override { engine.rebuildConnections(); }
            Engine& engine;
        };

        const ParamRefs refs;
        const bool effectTarget;
        const FactoryLookup factory;

        SampleStore store;
        AnalysisTap tap;
        MidiRouter router;
        std::array<NoteStage, numSynths> notes;
        struct PostedNote { juce::uint8 note = 0, velocity = 0, channel = 1; };
        SpscQueue<PostedNote> inbox;       // message thread writes, audio thread drains; sized in the constructor
        juce::MidiBuffer postedMidi;       // this block's drained notes at sample 0, sized in prepare
        std::atomic<int> dropped { 0 };
        juce::MidiBuffer graphMidi;   // the graph's own MIDI: unused, nothing is connected to it

        std::unique_ptr<Nodes> nodes;
        juce::AudioProcessorGraph graph;

        std::array<std::atomic<bool>, numDeviceIds> active {};
        DeviceSet present {};   // devices wired in the applied plan (a removed one stays until silent); under writers
        Plan applied;           // under writers
        bool dipping = false;   // the master is fading out or held for a rewiring; under writers
        mutable juce::CriticalSection writers;   // never the audio thread
        std::array<PadSampleRef, numPads> sources {};
        juce::AudioBuffer<float> monoScratch;     // the mono layout's two graph channels, sized in prepare

        double fs = 0.0;
        int blockCapacity = 0;
        std::atomic<bool> prepared { false };
        Rewire rewire { *this };   // last: destroyed first, so no posted rewiring outlives the graph
        Settle settle { *this };
    };
}
