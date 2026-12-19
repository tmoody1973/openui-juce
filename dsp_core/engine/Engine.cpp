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

        // The graph owns these; they live as long as the graph does. The switching gains (DeviceNode).
        DeviceNode *padsNode = nullptr, *masterNode = nullptr;
        std::array<DeviceNode*, numSynths> voiceNodes {}, filterNodes {};
        std::array<DeviceNode*, numFx> fxNodes {};
    };

    namespace
    {
        // fx{n}_input's choice index is the routing token (Parameters.cpp, paramFxInputChoices): 0 Auto, 1 Pads,
        // 2-4 Synth 1-3, 5-7 their pre-filter taps, 8-15 Fx 1-8, 16 Input.
        constexpr int tokenAuto = 0, tokenPads = 1, tokenSynth = 2, tokenPreFilter = 5, tokenFx = 8, tokenInput = 16,
                      numTokens = 17;
        constexpr double addRemoveSeconds = 0.020, dipSeconds = 0.010;   // spec 4
        constexpr int settleMs = 5;

        bool isFx (DeviceId id) noexcept     { return (int) id >= (int) DeviceId::fx1 && (int) id <= (int) DeviceId::fx8; }
        bool isSynth (DeviceId id) noexcept  { return (int) id >= (int) DeviceId::synth1 && (int) id <= (int) DeviceId::synth3; }
        int fxIndex (DeviceId id) noexcept    { return (int) id - (int) DeviceId::fx1; }
        int synthIndex (DeviceId id) noexcept { return (int) id - (int) DeviceId::synth1; }

        int tokenOf (DeviceId id) noexcept
        {
            if (id == DeviceId::pads)  return tokenPads;
            if (id == DeviceId::input) return tokenInput;
            return isSynth (id) ? tokenSynth + synthIndex (id) : tokenFx + fxIndex (id);
        }

        DeviceId deviceOfToken (int token) noexcept
        {
            if (token == tokenPads)       return DeviceId::pads;
            if (token == tokenInput)      return DeviceId::input;
            if (token < tokenPreFilter)   return synthId (token - tokenSynth);
            if (token < tokenFx)          return synthId (token - tokenPreFilter);
            return fxId (token - tokenFx);
        }
    }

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

        DeviceNode* added = nullptr;
        const auto add = [this, &added] (Device& d, int ins, int outs, const juce::MidiBuffer* midi, const juce::String& name,
                                          const juce::AudioParameterBool* bypass = nullptr, DeviceNode::FadeAt at = DeviceNode::FadeAt::output)
        {
            auto node = std::make_unique<DeviceNode> (d, ins, outs, midi, name, bypass, at);
            added = node.get();
            return graph.addNode (std::move (node), std::nullopt, EngineUpdate::none)->nodeID;
        };

        n.pads = std::make_unique<PadsDevice> (refs.pads, refs.pad, refs.seq, store);
        n.padsId = add (*n.pads, 0, 2, &router.pads(), "Pads", refs.rack.padsBypass);
        n.padsNode = added;
        n.preview = std::make_unique<PreviewPlayer> (store);
        n.previewId = add (*n.preview, 0, 2, nullptr, "Preview");

        for (size_t s = 0; s < numSynths; ++s)
        {
            // Bypass and the add/remove fade once on each path: the filter node fades the main path after the filter
            // (a ringing filter, decision 8's self-oscillation, still fades before it is disconnected), and the voice
            // node fades only its tap outputs 2-3, so the pre-filter tap goes silent too.
            n.voices[s] = std::make_unique<SynthDevice> (refs.synth[s]);
            n.filters[s] = std::make_unique<SynthFilter> (refs.synth[s]);
            n.voiceIds[s] = add (*n.voices[s], 0, 4, &notes[s].output(), "Synth " + juce::String (s + 1), refs.rack.synthBypass[s],
                                 DeviceNode::FadeAt::tap);
            n.voiceNodes[s] = added;
            n.filterIds[s] = add (*n.filters[s], 2, 2, nullptr, "Synth " + juce::String (s + 1) + " filter", refs.rack.synthBypass[s]);
            n.filterNodes[s] = added;
        }

        for (size_t i = 0; i < numFx; ++i)
        {
            n.fx[i] = std::make_unique<FxSlot> (refs.fx[i]);
            n.fx[i]->followTempo (&n.pads->sequencer().clock());
            n.fxIds[i] = add (*n.fx[i], 2, 2, nullptr, "Fx " + juce::String (i + 1));   // its bypass is the slot's own crossfade
            n.fxNodes[i] = added;
        }

        n.master = std::make_unique<MasterDevice> (refs.master);
        n.masterId = add (*n.master, 2, 2, nullptr, "Master", nullptr, DeviceNode::FadeAt::input);
        n.masterNode = added;
        n.tapDevice = std::make_unique<EngineTapDevice> (tap);
        n.tapId = add (*n.tapDevice, 2, 0, nullptr, "Analysis");
        n.outputId = graph.addNode (std::make_unique<EngineIO> (EngineIO::audioOutputNode), std::nullopt, EngineUpdate::none)->nodeID;

        if (effectTarget)
            n.inputId = graph.addNode (std::make_unique<EngineIO> (EngineIO::audioInputNode), std::nullopt, EngineUpdate::none)->nodeID;
    }

    /** AudioProcessorGraph's connection list is not thread-safe, and off the message thread its rebuild() is itself
        posted there (juce_AudioProcessorGraph.cpp:1958-1976), where it reads that list. So the graph is only changed
        on the message thread; anywhere else the rewiring is posted. */
    void Engine::rebuildConnections()
    {
        if (! juce::MessageManager::getInstance()->isThisTheMessageThread())   // the graph's own test (cpp:1965)
        {
            rewire.triggerAsyncUpdate();
            return;
        }

        const juce::ScopedLock lock (writers);

        if (! prepared.load())
        {
            rewireNow (false);
            return;
        }

        DeviceSet next {};

        for (int i = 0; i < numDeviceIds; ++i)
        {
            const auto id = (DeviceId) i;

            if (id == DeviceId::master)
                continue;

            if (! active[(size_t) i] && present[(size_t) i])   // switched off (setActive or a restore): fade out
                for (auto* node : nodesOf (id))
                    if (node->fadingOn())
                        node->fadeTo (false, addRemoveSeconds);

            next[(size_t) i] = active[(size_t) i] || (present[(size_t) i] && ! quiet (id));
        }

        next[(size_t) DeviceId::master] = true;
        auto plan = planRouting (next);
        bool latencyMoved = false;

        for (int i = 0; i < numDeviceIds; ++i)
            if (present[(size_t) i] && next[(size_t) i])
                for (auto* node : nodesOf ((DeviceId) i))
                    latencyMoved = latencyMoved || node->latencyStale();

        if (plan.edges != applied.edges || latencyMoved)
        {
            if (dipping || latencyMoved || needsDip (plan.edges))
            {
                if (! dipping)
                {
                    nodes->masterNode->fadeTo (false, dipSeconds);
                    dipping = true;
                }

                if (! nodes->masterNode->silent())
                {
                    settle.startTimer (settleMs);
                    return;
                }
            }

            applyPlan (plan);
        }
        else
        {
            applied.diagnostics = plan.diagnostics;
            applied.heard = plan.heard;
        }

        for (int i = 0; i < numDeviceIds; ++i)   // spec 4: disconnected now, so reset (re-added, it starts clean)
            if (present[(size_t) i] && ! next[(size_t) i])
                for (auto* node : nodesOf ((DeviceId) i))
                    node->requestReset();

        present = next;

        if (dipping)
        {
            nodes->masterNode->fadeTo (true, dipSeconds);
            dipping = false;
        }

        bool inFlight = false;

        for (int i = 0; i < numDeviceIds; ++i)
        {
            const auto id = (DeviceId) i;

            if (id == DeviceId::master || ! present[(size_t) i])
                continue;

            if (active[(size_t) i])   // wired now, so an added device fades in from silence
            {
                for (auto* node : nodesOf (id))
                    if (! node->fadingOn())
                        node->fadeTo (true, addRemoveSeconds);
            }
            else
            {
                inFlight = true;   // still fading out; disconnected by a later call
            }
        }

        if (inFlight)
            settle.startTimer (settleMs);
        else
            settle.stopTimer();
    }

    /** No audio: every switch is immediate (gains snap; nothing is fading or dipped). Unless `force`, the graph is
        only touched when the plan changed (a host's timer calls this while nothing is prepared). */
    void Engine::rewireNow (bool force)
    {
        for (int i = 0; i < numDeviceIds; ++i)
        {
            present[(size_t) i] = active[(size_t) i].load() || (DeviceId) i == DeviceId::master;

            for (auto* node : nodesOf ((DeviceId) i))
                if (force || node->fadingOn() != present[(size_t) i])
                    node->fadeTo (present[(size_t) i], 0.0);
        }

        if (force || dipping)
            nodes->masterNode->fadeTo (true, 0.0);

        dipping = false;
        settle.stopTimer();
        auto plan = planRouting (present);

        if (force || plan.edges != applied.edges)
            applyPlan (plan);
        else
        {
            applied.diagnostics = plan.diagnostics;
            applied.heard = plan.heard;
        }
    }

    /** Spec 2.4 over the devices in `wired`. */
    Engine::Plan Engine::planRouting (const DeviceSet& wired) const
    {
        const auto& n = *nodes;
        Plan plan;
        std::vector<DeviceId> order;   // the rack top to bottom; the effect target's input heads it

        for (int i = 0; i < numDeviceIds; ++i)
            if ((DeviceId) i != DeviceId::master && wired[(size_t) i])
                order.push_back ((DeviceId) i);

        std::stable_sort (order.begin(), order.end(), [this] (DeviceId a, DeviceId b)
        {
            return positionOf (a) < positionOf (b);   // ties keep device index order (pads, synth1-3, fx1-8)
        });

        const auto& names = refs.fx[0].input->choices;
        std::array<int, numTokens> takenBy;   // the effect taking each output, -1 none
        std::array<int, numFx> takes {};      // each effect's accepted input token, 0 none
        takenBy.fill (-1);

        const auto loops = [&takes] (int token, int fx)
        {
            for (int hops = 0; token >= tokenFx && token < tokenInput && hops <= numFx; ++hops)
            {
                if (token - tokenFx == fx)
                    return true;

                token = takes[(size_t) (token - tokenFx)];
            }

            return false;
        };

        for (size_t k = 0; k < order.size(); ++k)
        {
            if (! isFx (order[k]))
                continue;

            const auto fx = fxIndex (order[k]);
            const auto me = names[tokenFx + fx];
            const auto choice = refs.fx[(size_t) fx].input->getIndex();
            const auto token = choice != tokenAuto ? choice : (k > 0 ? tokenOf (order[k - 1]) : tokenAuto);
            const auto source = names[token];

            auto& heard = plan.heard[(size_t) fx];

            if (token == tokenAuto)
                heard.silence = me + " has no device above it; " + me + " gets silence.";
            else if (! wired[(size_t) deviceOfToken (token)])
                heard.silence = me + " takes " + source + ", which is not in the rack; " + me + " gets silence.";
            else if (loops (token, fx))
                heard.silence = me + " taking " + source + " would make a loop; " + me + " gets silence.";
            else if (takenBy[(size_t) token] >= 0)
                heard.silence = names[tokenFx + takenBy[(size_t) token]] + " and " + me + " both take " + source + "; " + me + " gets silence.";
            else
            {
                takenBy[(size_t) token] = fx;
                takes[(size_t) fx] = token;
                heard.source = source;
            }

            if (heard.silence.isNotEmpty())
                plan.diagnostics.add (heard.silence);
        }

        const auto edge = [&plan] (EngineNodeId from, EngineNodeId to, int channel = 0) { plan.edges.push_back ({ from.uid, to.uid, channel }); };
        const auto out = [&n] (int token)
        {
            if (token == tokenPads)      return n.padsId;
            if (token == tokenInput)     return n.inputId;
            if (token < tokenPreFilter)  return n.filterIds[(size_t) (token - tokenSynth)];
            if (token < tokenFx)         return n.voiceIds[(size_t) (token - tokenPreFilter)];
            return n.fxIds[(size_t) (token - tokenFx)];
        };
        const auto into = [&] (int token) { return takenBy[(size_t) token] >= 0 ? n.fxIds[(size_t) takenBy[(size_t) token]] : n.masterId; };

        for (const auto id : order)
        {
            edge (out (tokenOf (id)), into (tokenOf (id)));   // an output no effect takes goes to the master sum

            if (isSynth (id))
            {
                const auto s = synthIndex (id);
                edge (n.voiceIds[(size_t) s], n.filterIds[(size_t) s]);

                if (takenBy[(size_t) (tokenPreFilter + s)] >= 0)   // the tap feeds its effect; the filter still feeds on
                    edge (n.voiceIds[(size_t) s], into (tokenPreFilter + s), 2);
            }
        }

        edge (n.previewId, n.masterId);   // Amendment 15: always, before master volume and the limiter
        edge (n.masterId, n.outputId);
        edge (n.masterId, n.tapId);
        std::sort (plan.edges.begin(), plan.edges.end());
        return plan;
    }

    void Engine::applyPlan (const Plan& plan)
    {
        for (const auto& c : graph.getConnections())
            graph.removeConnection (c, EngineUpdate::none);

        for (const auto& [from, to, first] : plan.edges)
            for (int ch = 0; ch < 2; ++ch)
                graph.addConnection ({ { EngineNodeId { from }, first + ch }, { EngineNodeId { to }, ch } }, EngineUpdate::none);

        for (int i = 0; i < numDeviceIds; ++i)
            for (auto* node : nodesOf ((DeviceId) i))
                node->refreshLatency();

        graph.rebuild();   // immediate on the message thread (juce_AudioProcessorGraph.cpp:1958-1976); sums the latencies
        applied = plan;

        if (onRebuilt != nullptr)
            onRebuilt();
    }

    /** A change is safe without the master dip only when every connection it adds or removes touches a device whose
        gain is 0 (one being added before its fade-in, one removed after its fade-out). */
    bool Engine::needsDip (const Edges& next) const
    {
        Edges changed;
        std::set_symmetric_difference (next.begin(), next.end(), applied.edges.begin(), applied.edges.end(), std::back_inserter (changed));

        const auto quietNode = [this] (juce::uint32 uid)
        {
            for (int i = 0; i < numDeviceIds; ++i)
                for (auto* node : nodesOf ((DeviceId) i))
                    if (graph.getNodeForId (EngineNodeId { uid })->getProcessor() == node)
                        return quiet ((DeviceId) i);

            return false;   // the master, the input, the preview, the output and the tap are never quiet
        };

        return std::any_of (changed.begin(), changed.end(), [&] (const auto& e) { return ! quietNode (std::get<0> (e)) && ! quietNode (std::get<1> (e)); });
    }

    std::vector<DeviceNode*> Engine::nodesOf (DeviceId id) const
    {
        const auto& n = *nodes;

        if (id == DeviceId::pads)   return { n.padsNode };
        if (id == DeviceId::master) return { n.masterNode };
        if (isSynth (id))           return { n.voiceNodes[(size_t) synthIndex (id)], n.filterNodes[(size_t) synthIndex (id)] };
        if (isFx (id))              return { n.fxNodes[(size_t) fxIndex (id)] };
        return {};   // the input is the graph's own IO node: it switches with no fade (nothing switches it in the product)
    }

    bool Engine::quiet (DeviceId id) const
    {
        const auto list = nodesOf (id);
        return ! list.empty() && std::all_of (list.begin(), list.end(), [] (const DeviceNode* node) { return node->silent(); });
    }

    int Engine::positionOf (DeviceId id) const
    {
        const auto& r = refs.rack;

        if (id == DeviceId::pads)  return r.padsPosition->get();
        if (id == DeviceId::input) return 0;   // above the rack: an effect with nothing else above it hears the input
        return isSynth (id) ? r.synthPosition[(size_t) synthIndex (id)]->get() : r.fxPosition[(size_t) fxIndex (id)]->get();
    }

    juce::StringArray Engine::routingDiagnostics() const
    {
        const juce::ScopedLock lock (writers);
        return applied.diagnostics;
    }

    Engine::Heard Engine::effectHears (int slot) const
    {
        const juce::ScopedLock lock (writers);
        return slot >= 0 && slot < numFx ? applied.heard[(size_t) slot] : Heard {};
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

        if (juce::MessageManager::getInstance()->isThisTheMessageThread())
            rewireNow (true);   // the parameters may have moved since the last rewiring; no audio runs, so nothing fades
        else
            rebuildConnections();   // posted: the graph's connections are only changed on the message thread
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
        return graph.getLatencySamples();   // set from the render sequence (cpp:1990): the longest path to the output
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
            rebuildConnections();   // fades per spec 4 once prepared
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

        rebuildConnections();   // on the message thread now (fading if prepared), else posted there

        for (int pad = 0; pad < numPads; ++pad)
        {
            setPattern (pad, s.patterns[(size_t) pad]);
            setPadSampleRef (pad, s.pads[(size_t) pad]);
        }
    }
}
