namespace dspcore
{
    namespace
    {
        using EngineNodeId = juce::AudioProcessorGraph::NodeID;
        using EngineUpdate = juce::AudioProcessorGraph::UpdateKind;
        using EngineIO = juce::AudioProcessorGraph::AudioGraphIOProcessor;

        /** The analysis tap as a graph device: it reads the master's output (2 inputs, no outputs). */
        class EngineTapDevice final : public Device
        {
        public:
            explicit EngineTapDevice (AnalysisTap& t) : tap (t) {}

            void prepare (double sampleRate, int maxBlock) override { tap.prepare (sampleRate, maxBlock); }
            void reset() noexcept override {}
            void process (juce::AudioBuffer<float>& audio, const juce::MidiBuffer&) noexcept DSPCORE_NONBLOCKING override { tap.push (audio); }

        private:
            AnalysisTap& tap;
        };
    }

    /** The devices and their graph node IDs. The graph owns the DeviceNode adapters; this owns the devices. */
    struct Engine::Nodes
    {
        std::unique_ptr<PadsDevice> pads;
        std::unique_ptr<PreviewPlayer> preview;
        std::array<std::unique_ptr<SynthDevice>, numSynths> voices;
        std::array<std::unique_ptr<SynthFilter>, numSynths> filters;
        std::array<std::unique_ptr<FxSlot>, numFx> fx;
        std::unique_ptr<MasterDevice> master;
        std::unique_ptr<EngineTapDevice> tapDevice;

        EngineNodeId padsId, previewId, masterId, tapId, inputId, outputId;
        std::array<EngineNodeId, numSynths> voiceIds, filterIds;
        std::array<EngineNodeId, numFx> fxIds;
    };

    Engine::Engine (const ParamRefs& r, bool effect, FactoryLookup f)
        : refs (r), effectTarget (effect), factory (std::move (f)), nodes (std::make_unique<Nodes>())
    {
        active[(size_t) DeviceId::pads] = true;     // design 6.10.1: a fresh instance has pads and synth 1
        active[(size_t) DeviceId::synth1] = true;
        active[(size_t) DeviceId::master] = true;   // always last in the chain (CLAUDE.md 4.3)
        active[(size_t) DeviceId::input] = effectTarget;
        inbox.resize (noteInboxCapacity);
        buildGraph();
        rebuildConnections();
    }

    Engine::~Engine() = default;

    /** Message thread. Nodes are added in processing order where nothing connects them: the pads first, so the
        sequencer clock has this block's tempo before any effect slot reads it (createOrderedNodeList keeps
        unconnected nodes in ID order, juce_AudioProcessorGraph.cpp:1129-1152). */
    void Engine::buildGraph()
    {
        auto& n = *nodes;
        graph.setPlayConfigDetails (effectTarget ? 2 : 0, 2, 48000.0, 512);   // before the IO nodes read it (cpp:2179)

        const auto add = [this] (Device& d, int ins, int outs, const juce::MidiBuffer* midi, const juce::String& name)
        {
            return graph.addNode (std::make_unique<DeviceNode> (d, ins, outs, midi, name), std::nullopt, EngineUpdate::none)->nodeID;
        };

        n.pads = std::make_unique<PadsDevice> (refs.pads, refs.pad, refs.seq, store);
        n.padsId = add (*n.pads, 0, 2, &router.pads(), "Pads");
        n.preview = std::make_unique<PreviewPlayer> (store);
        n.previewId = add (*n.preview, 0, 2, nullptr, "Preview");

        for (size_t s = 0; s < numSynths; ++s)
        {
            n.voices[s] = std::make_unique<SynthDevice> (refs.synth[s]);
            n.filters[s] = std::make_unique<SynthFilter> (refs.synth[s]);
            n.voiceIds[s] = add (*n.voices[s], 0, 2, &notes[s].output(), "Synth " + juce::String (s + 1));
            n.filterIds[s] = add (*n.filters[s], 2, 2, nullptr, "Synth " + juce::String (s + 1) + " filter");
        }

        for (size_t i = 0; i < numFx; ++i)
        {
            n.fx[i] = std::make_unique<FxSlot> (refs.fx[i]);
            n.fx[i]->followTempo (&n.pads->sequencer().clock());
            n.fxIds[i] = add (*n.fx[i], 2, 2, nullptr, "Fx " + juce::String (i + 1));
        }

        n.master = std::make_unique<MasterDevice> (refs.master);
        n.masterId = add (*n.master, 2, 2, nullptr, "Master");
        n.tapDevice = std::make_unique<EngineTapDevice> (tap);
        n.tapId = add (*n.tapDevice, 2, 0, nullptr, "Analysis");
        n.outputId = graph.addNode (std::make_unique<EngineIO> (EngineIO::audioOutputNode), std::nullopt, EngineUpdate::none)->nodeID;

        if (effectTarget)
            n.inputId = graph.addNode (std::make_unique<EngineIO> (EngineIO::audioInputNode), std::nullopt, EngineUpdate::none)->nodeID;
    }

    /** Level 1 (spec 2.3): every active source to the master; synth voices always feed their filter.
        AudioProcessorGraph's connection list is not thread-safe, and off the message thread its rebuild() is
        itself posted there (juce_AudioProcessorGraph.cpp:1958-1976), where it reads that list. So the graph is
        only changed on the message thread; anywhere else the rewiring is posted. */
    void Engine::rebuildConnections()
    {
        if (! juce::MessageManager::getInstance()->isThisTheMessageThread())   // the graph's own test (cpp:1965)
        {
            rewire.triggerAsyncUpdate();
            return;
        }

        const juce::ScopedLock lock (writers);
        auto& n = *nodes;

        for (const auto& c : graph.getConnections())
            graph.removeConnection (c, EngineUpdate::none);

        const auto connect = [this] (EngineNodeId from, EngineNodeId to)
        {
            for (int ch = 0; ch < 2; ++ch)
                graph.addConnection ({ { from, ch }, { to, ch } }, EngineUpdate::none);
        };

        if (isActive (DeviceId::pads))
            connect (n.padsId, n.masterId);

        connect (n.previewId, n.masterId);   // Amendment 15: always, before master volume and the limiter

        for (size_t s = 0; s < numSynths; ++s)
        {
            connect (n.voiceIds[s], n.filterIds[s]);

            if (isActive (synthId ((int) s)))
                connect (n.filterIds[s], n.masterId);
        }

        if (effectTarget && isActive (DeviceId::input))
            connect (n.inputId, n.masterId);

        connect (n.masterId, n.outputId);
        connect (n.masterId, n.tapId);
        graph.rebuild();   // immediate on the message thread (juce_AudioProcessorGraph.cpp:1958-1976)
    }

    /** Hosts may call this off the message thread; the graph's prepare rebuilds at once on any thread
        (RebuildKind::immediate), so it holds the writer lock against a concurrent rewiring. */
    void Engine::prepare (double sampleRate, int maxBlock)
    {
        const juce::ScopedLock lock (writers);
        prepared = false;
        fs = sampleRate;
        blockCapacity = juce::jmax (1, maxBlock);
        router.prepare();
        monoScratch.setSize (2, blockCapacity);
        postedMidi.ensureSize ((size_t) noteInboxCapacity * 16);   // a 3-byte event takes 9 bytes (juce_MidiBuffer.cpp)

        for (auto& stage : notes)
            stage.prepare();

        graph.setPlayConfigDetails (effectTarget ? 2 : 0, 2, sampleRate, blockCapacity);
        graph.prepareToPlay (sampleRate, blockCapacity);   // prepares every node, then builds the sequence (cpp:1843-1855)
        prepared = true;
    }

    /** The pads device set the store active in its prepare; this is the matching end (ruling 2a). */
    void Engine::releaseResources()
    {
        const juce::ScopedLock lock (writers);
        prepared = false;
        graph.releaseResources();
        store.setAudioActive (false);
    }

    int Engine::latencySamples() const
    {
        return graph.getLatencySamples();   // set from the render sequence (cpp:1990): L_lim at level 1
    }

    void Engine::process (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi, const juce::AudioPlayHead* playHead) noexcept DSPCORE_NONBLOCKING
    {
        const auto total = audio.getNumSamples();

        if (total <= 0)
            return;

        if (! prepared.load())
        {
            audio.clear();
            return;
        }

        // juce_AudioPlayHead.h:537. The host's object; Position is a value, so nothing is allocated.
        const auto position = playHead != nullptr ? playHead->getPosition() : Position {};

        drainInbox();

        for (int start = 0; start < total; start += blockCapacity)
            processChunk (audio, midi, start, juce::jmin (blockCapacity, total - start), position);
    }

    void Engine::processChunk (juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi, int start, int length,
                               const Position& position) noexcept DSPCORE_NONBLOCKING
    {
        // Refers to the host's channels, or the mono layout's scratch pair; under 32 channels no allocation
        // (juce_AudioSampleBuffer.h:118, :201).
        const auto mono = audio.getNumChannels() == 1;
        juce::AudioBuffer<float> chunk (mono ? monoScratch.getArrayOfWritePointers() : audio.getArrayOfWritePointers(),
                                        mono ? 2 : juce::jmin (audio.getNumChannels(), 2), mono ? 0 : start, length);

        if (mono)
            monoIn (audio, start, length);

        if (effectTarget)
            clearNonFinite (chunk);

        followPlayHead (position, start);
        const std::array<bool, numSynths> activeSynths { isActive (DeviceId::synth1), isActive (DeviceId::synth2), isActive (DeviceId::synth3) };

        if (start == 0 && postedMidi.getNumEvents() > 0)   // posted notes lead the first chunk, at its sample 0
        {
            router.route (postedMidi, 0, length, activeSynths);
            router.routeMore (midi, start, length, activeSynths);
        }
        else
        {
            router.route (midi, start, length, activeSynths);
        }

        for (size_t s = 0; s < numSynths; ++s)
            notes[s].process (router.synth ((int) s));

        graphMidi.clear();
        graph.processBlock (chunk, graphMidi);   // node callback lock: the one allowed exception (cpp:922)

        if (mono)
            monoOut (audio, start, length);
    }

    bool Engine::postNote (int note, int velocity, int channel) noexcept
    {
        if (note < 0 || note > 127 || velocity < 0 || velocity > 127 || channel < 1 || channel > 16)
            return false;

        const auto written = inbox.write (1, [=] (int) { return PostedNote { (juce::uint8) note, (juce::uint8) velocity, (juce::uint8) channel }; });

        if (written == 0)
            ++dropped;

        return written == 1;
    }

    /** Once per process(): the posted notes become events on their own channel at sample 0, the same bytes the host would send
        (a velocity-0 post is a note-off). Nothing allocates: postedMidi was sized in prepare(). */
    void Engine::drainInbox() noexcept DSPCORE_NONBLOCKING
    {
        postedMidi.clear();

        inbox.drain ([this] (const PostedNote& n)
        {
            const juce::uint8 bytes[3] { (juce::uint8) ((n.velocity > 0 ? 0x90 : 0x80) | (n.channel - 1)), n.note, n.velocity };
            postedMidi.addEvent (bytes, 3, 0);
        });
    }

    /** Spec 1: mono input feeds both channels. */
    void Engine::monoIn (const juce::AudioBuffer<float>& audio, int start, int length) noexcept DSPCORE_NONBLOCKING
    {
        for (int ch = 0; ch < 2; ++ch)
            juce::FloatVectorOperations::copy (monoScratch.getWritePointer (ch), audio.getReadPointer (0, start), length);
    }

    /** Spec 1: mono output is (L+R)/2. */
    void Engine::monoOut (juce::AudioBuffer<float>& audio, int start, int length) noexcept DSPCORE_NONBLOCKING
    {
        auto* out = audio.getWritePointer (0, start);
        const auto* l = monoScratch.getReadPointer (0);
        const auto* r = monoScratch.getReadPointer (1);

        for (int i = 0; i < length; ++i)
            out[i] = 0.5f * (l[i] + r[i]);
    }

    /** Ruling 2d: the sequencer clock follows the playhead every block; no playhead means the internal clock.
        A split block's later chunks get the ppq advanced by their offset. */
    void Engine::followPlayHead (const Position& position, int offset) noexcept DSPCORE_NONBLOCKING
    {
        auto& clock = nodes->pads->sequencer().clock();

        if (! position.hasValue())
        {
            clock.setHost (std::nullopt, std::nullopt, false);
            return;
        }

        std::optional<double> ppq, bpm;

        if (const auto b = position->getBpm())
            bpm = *b;

        if (const auto p = position->getPpqPosition())
            ppq = *p + (bpm.has_value() ? (double) offset * *bpm / (60.0 * fs) : 0.0);

        clock.setHost (ppq, bpm, position->getIsPlaying());
    }

    void Engine::clearNonFinite (juce::AudioBuffer<float>& audio) noexcept DSPCORE_NONBLOCKING
    {
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        {
            auto* d = audio.getWritePointer (ch);

            for (int i = 0; i < audio.getNumSamples(); ++i)
                if (! std::isfinite (d[i]))
                    d[i] = 0.0f;
        }
    }

    void Engine::setActive (DeviceId id, bool on)
    {
        if (id == DeviceId::master || (id == DeviceId::input && ! effectTarget))
            return;

        const juce::ScopedLock lock (writers);

        if (active[(size_t) id].exchange (on) != on)
            rebuildConnections();
    }

    bool Engine::isActive (DeviceId id) const
    {
        return active[(size_t) id].load();
    }

    std::uint32_t Engine::padHitCount (int pad) const noexcept
    {
        return nodes->pads->hitCount (pad);
    }

    Sequencer& Engine::sequencer() noexcept
    {
        return nodes->pads->sequencer();
    }

    bool Engine::setPattern (int pad, const Sequencer::Pattern& steps)
    {
        const juce::ScopedLock lock (writers);
        return sequencer().setPattern (pad, steps);
    }

    bool Engine::setEffectType (int slot, int type)
    {
        if (slot < 0 || slot >= numFx)
            return false;

        const juce::ScopedLock lock (writers);
        return setFxTypeWithDefaults (refs.fx[(size_t) slot], type);
    }

    //==============================================================================
    LoadResult Engine::loadFactory (int pad, const juce::String& name)
    {
        const PadSampleRef ref { PadSampleRef::Kind::factory, name };
        auto result = loadRef (pad, ref);

        if (result.ok)
            setPadSampleRef (pad, ref);

        return result;
    }

    LoadResult Engine::loadFile (int pad, const juce::File& file)
    {
        const PadSampleRef ref { PadSampleRef::Kind::file, file.getFullPathName() };
        auto result = loadRef (pad, ref);

        if (result.ok)
            setPadSampleRef (pad, ref);

        return result;
    }

    /** Loads a source without recording it. */
    LoadResult Engine::loadRef (int pad, const PadSampleRef& ref)
    {
        if (ref.kind == PadSampleRef::Kind::file)
            return store.load (pad, juce::File (ref.value));

        const auto sound = factory != nullptr ? factory (ref.value) : FactorySound {};

        if (sound.data == nullptr)
            return { false, "no factory sound \"" + ref.value + "\"", 0.0, 0.0 };

        if (sound.loop)   // loops are library sounds to audition, not pad sounds
            return { false, "\"" + ref.value + "\" is a loop; pads take one-shots", 0.0, 0.0 };

        return store.loadFromMemory (pad, sound.data, sound.size, ref.value);
    }

    bool Engine::audition (const juce::String& libraryName)
    {
        const auto sound = factory != nullptr ? factory (libraryName) : FactorySound {};
        return sound.data != nullptr && store.loadPreviewFromMemory (sound.data, sound.size, libraryName).ok;
    }

    void Engine::stopAudition()
    {
        store.unloadPreview();   // an emptied slot: the audio thread fades out and stops
    }

    bool Engine::isAuditioning() const noexcept
    {
        return nodes->preview->busy();
    }

    double Engine::auditionSeconds (const juce::String& libraryName) const
    {
        const auto sound = factory != nullptr ? factory (libraryName) : FactorySound {};
        return sound.data != nullptr ? store.memorySeconds (sound.data, sound.size) : 0.0;
    }

    void Engine::setPadSampleRef (int pad, const PadSampleRef& ref)
    {
        if (pad < 0 || pad >= numPads)
            return;

        const juce::ScopedLock lock (writers);
        sources[(size_t) pad] = ref;
    }

    PadSampleRef Engine::padSampleRef (int pad) const
    {
        if (pad < 0 || pad >= numPads)
            return {};

        const juce::ScopedLock lock (writers);
        return sources[(size_t) pad];
    }

    /** Brings the store in line with the recorded sources and never writes a source back: a restore that
        lands while this runs keeps its sources, and the load queued after it brings their samples. */
    juce::StringArray Engine::loadPadSampleRefs()
    {
        juce::StringArray failures;

        for (int pad = 0; pad < numPads; ++pad)
        {
            const auto ref = padSampleRef (pad);

            if (ref.kind == PadSampleRef::Kind::none)
            {
                store.unload (pad);
                continue;
            }

            if (const auto result = loadRef (pad, ref); ! result.ok)
                failures.add ("pad " + juce::String (pad + 1) + ": " + result.reason);
        }

        return failures;
    }

    //==============================================================================
    juce::ValueTree Engine::saveState() const
    {
        const juce::ScopedLock lock (writers);
        RackState s;

        for (size_t i = 0; i < s.active.size(); ++i)
            s.active[i] = active[i].load();

        for (int pad = 0; pad < numPads; ++pad)
        {
            s.pads[(size_t) pad] = padSampleRef (pad);
            s.patterns[(size_t) pad] = nodes->pads->sequencer().storedPattern (pad);
        }

        return savedstate::write (s);
    }

    void Engine::restoreState (const juce::ValueTree& tree)
    {
        if (! tree.hasType (savedstate::root))
            return;

        const auto s = savedstate::read (tree);
        const juce::ScopedLock lock (writers);   // one step against every other writer, from any thread

        for (int i = 0; i < numDeviceIds; ++i)
            if ((DeviceId) i != DeviceId::master && (DeviceId) i != DeviceId::input)
                active[(size_t) i] = s.active[(size_t) i];

        rebuildConnections();   // at once on the message thread, else posted there

        for (int pad = 0; pad < numPads; ++pad)
        {
            setPattern (pad, s.patterns[(size_t) pad]);
            setPadSampleRef (pad, s.pads[(size_t) pad]);
        }
    }
}
