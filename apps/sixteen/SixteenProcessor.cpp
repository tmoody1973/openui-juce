#include "SixteenProcessor.h"
#include "SixteenEditor.h"
#include <SixteenKitData.h>

SixteenProcessor::BusesProperties SixteenProcessor::makeBuses()
{
    auto buses = BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true);

   #if ! JucePlugin_IsSynth
    buses = buses.withInput ("Input", juce::AudioChannelSet::stereo(), true);
   #endif

    return buses;
}

juce::AudioProcessorValueTreeState::ParameterLayout SixteenProcessor::makeLayout (dspcore::ParamRefs& refsOut)
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
    refsOut = dspcore::addParameters (all);
    return { all.begin(), all.end() };
}

namespace
{
    /** A factory sound by manifest name, from the embedded kit and loops ("kick_deep" is resource "kick_deep_wav").
        Loops are named loop_* (tools/kitgen); they audition but never load onto a pad. */
    dspcore::Engine::FactorySound sixteenKitSound (const juce::String& name)
    {
        int size = 0;
        const auto* data = SixteenKitData::getNamedResource ((name + "_wav").toRawUTF8(), size);
        return { data, (size_t) juce::jmax (0, size), name.startsWith ("loop_") };
    }
}

SixteenProcessor::SixteenProcessor() : SixteenProcessor (dspcore::Engine::FactoryLookup (sixteenKitSound)) {}

SixteenProcessor::SixteenProcessor (dspcore::Engine::FactoryLookup lookup)
    : AudioProcessor (makeBuses()),
      apvts (*this, nullptr, dspcore::savedstate::params, makeLayout (params)),
      engine (params, JucePlugin_IsSynth == 0, std::move (lookup))
{
    padsCapRaw = apvts.getRawParameterValue ("pads_cap");
    jassert (padsCapRaw != nullptr);
    engine.onRebuilt = [this] { reportLatency(); };   // spec 2.4: the host hears the new latency with each rebuild
    loadKitReferences();
    loadPadsInBackground();
    startTimerHz (30);
}

SixteenProcessor::~SixteenProcessor()
{
    stopTimer();
    loader.removeAllJobs (false, 5000);   // a running load finishes; nothing new starts
}

/** Each kit sound goes to its manifest pad (0-based); loops have no pad. */
void SixteenProcessor::loadKitReferences()
{
    int size = 0;
    const auto* json = SixteenKitData::getNamedResource ("manifest_json", size);
    const auto manifest = juce::JSON::parse (juce::String::fromUTF8 (json, size));

    if (const auto* files = manifest["files"].getArray())
        for (const auto& file : *files)
            if (! file["pad"].isVoid())
                engine.setPadSampleRef ((int) file["pad"], { dspcore::PadSampleRef::Kind::factory, file["name"].toString() });

    jassert (engine.padSampleRef (0).kind == dspcore::PadSampleRef::Kind::factory);   // the manifest was read
}

/** Decoding runs on the loader thread; the sample store swaps each pad in lock-free. Serial, so a restore
    queued after the kit load wins. */
void SixteenProcessor::loadPadsInBackground()
{
    loader.addJob ([this]
    {
        for (const auto& failure : engine.loadPadSampleRefs())
            { juce::ignoreUnused (failure); DBG ("Sixteen: " << failure); }   // DBG is empty in Release
    });
}

/** Message thread, every tick: frees retired sample buffers, drains the analysis tap (so meters and loudness
    advance with no editor open), forwards the 26 s limit switch to the sample store, and lets the rack follow its
    parameters (positions, inputs, a slot's latency; spec 2.4). A rebuild reports the latency itself (onRebuilt). */
void SixteenProcessor::timerCallback()
{
    engine.samples().collectGarbage();
    drainAnalysis();
    applyPadsCap();
    engine.rebuildConnections();   // nothing happens when nothing moved
}

void SixteenProcessor::reportLatency()
{
    if (const auto latency = engine.latencySamples(); latency != getLatencySamples())
        setLatencySamples (latency);   // juce_AudioProcessor.h:853: tells the host
}

void SixteenProcessor::drainAnalysis()
{
    // Engine::prepare and releaseResources hold writerLock() around AnalysisTap::prepare (via graph.prepareToPlay), and
    // the audio thread never takes it. Try, never block: a busy tick (a re-prepare in progress) is skipped.
    const juce::ScopedTryLock tryLock (engine.writerLock());

    if (tryLock.isLocked() && tapPrepared.load())
    {
        latest = engine.analysis().read();
        engine.analysis().copyScope (scope.data(), scopeSamples);   // the same drain: the audio thread does nothing new for the scope
        loudnessHistory.add ((juce::Time::getMillisecondCounterHiRes() - createdMs) / 1000.0, (float) latest.shortTerm);
    }
}

sixteen::LoudnessHost SixteenProcessor::toolLoudnessHost()
{
    sixteen::LoudnessHost host;

    host.capture = [this]
    {
        sixteen::LoudnessCapture c;
        c.integrated = latest.integrated;
        c.truePeak = latest.truePeakDb;   // the latest block's, only while a re-prepare holds the lock below

        // The capture reads the tap's loudness meter, which prepare() reallocates under writerLock(): try, never block (as the drain does).
        if (const juce::ScopedTryLock tryLock (engine.writerLock()); tryLock.isLocked() && tapPrepared.load())
        {
            const auto report = engine.analysis().capture (dspcore::Standard::ebuR128);
            c.integrated = report.integrated;
            c.truePeak = report.maxTruePeakDb;
        }

        const auto point = [] (const dspcore::LoudnessHistory::Point& p) { return sixteen::LoudnessPoint { p.seconds, (double) p.lufs }; };

        for (const auto& p : loudnessHistory.points())
            c.history.push_back (point (p));

        for (const auto& p : loudnessHistory.loudest (5))   // dsp-spec 3.6: the five highest, at least 3 s apart
            c.loudest.push_back (point (p));

        return c;
    };

    return host;
}

void SixteenProcessor::copyScope (float* dest, int n) const
{
    const auto have = juce::jmin (n, scopeSamples);
    std::fill (dest, dest + (n - have), 0.0f);
    std::copy (scope.end() - have, scope.end(), dest + (n - have));
}

/** The cap is an atomic flag the loader reads; the audio thread never sees the parameter for it. Applied on change. */
void SixteenProcessor::applyPadsCap()
{
    const int on = padsCapRaw != nullptr && padsCapRaw->load() >= 0.5f ? 1 : 0;

    if (on != appliedPadsCap)
    {
        appliedPadsCap = on;
        engine.samples().setCapEnabled (on != 0);
    }
}

void SixteenProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    tapPrepared.store (true);
    reportLatency();
}

void SixteenProcessor::releaseResources()
{
    tapPrepared.store (false);
    engine.releaseResources();
}

/** Spec 1: the instrument has no input and stereo out (mono out refused); the effect is stereo in and out, or mono
    in and out (the engine feeds mono to both channels and returns (L+R)/2). */
bool SixteenProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();

   #if JucePlugin_IsSynth
    return out == juce::AudioChannelSet::stereo() && layouts.getMainInputChannelSet().isDisabled();
   #else
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono())
           && layouts.getMainInputChannelSet() == out;
   #endif
}

void SixteenProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    engine.process (buffer, midi, getPlayHead());   // splits big blocks, returns at once on 0 samples
}

juce::AudioProcessorEditor* SixteenProcessor::createEditor()
{
    return new SixteenEditor (*this);
}

/** Saved state: the engine's Sixteen tree (Rack, Pads, Patterns, Panel, Connections) plus Params. Any thread; under
    the engine's writer lock, so it never sees half of a restore. The Panel node's `source` is the panel source. */
void SixteenProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree tree;

    {
        const juce::ScopedLock lock (engine.writerLock());
        tree = engine.saveState();
        tree.addChild (apvts.copyState(), -1, nullptr);
    }

    tree.getOrCreateChildWithName (dspcore::savedstate::panel, nullptr).setProperty ("source", panelSource(), nullptr);

    // One 0/1 per device id: the slots a panel has placed (decision 023), and those a header's remove key took off (S9).
    auto panelNode = tree.getChildWithName (dspcore::savedstate::panel);
    panelNode.setProperty ("placed", dspcore::savedstate::writeFlags (placed), nullptr);
    panelNode.setProperty ("removed", dspcore::savedstate::writeFlags (removed), nullptr);
    panelNode.setProperty ("editsApplied", dspcore::savedstate::writeFlags (editsApplied), nullptr);

    juce::MemoryOutputStream stream (destData, false);
    tree.writeToStream (stream);
}

void SixteenProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto restored = juce::ValueTree::readFromData (data, (size_t) sizeInBytes);

    if (! restored.hasType (dspcore::savedstate::root))
        return;

    // Hosts call this on any thread. The engine's writer lock makes parameters and rack one step against every
    // other writer (setActive, setPattern, setEffectType, a save); the graph rewiring itself goes to the message
    // thread (Engine::rebuildConnections). replaceState is thread-safe (juce_AudioProcessorValueTreeState.h:396-404).
    {
        const juce::ScopedLock lock (engine.writerLock());

        if (const auto parameters = restored.getChildWithName (apvts.state.getType()); parameters.isValid())
            apvts.replaceState (parameters.createCopy());   // fx types keep their saved p-values: only setEffectType writes defaults

        engine.restoreState (restored);
    }

    setPanelSource (restored.getChildWithName (dspcore::savedstate::panel)["source"].toString());   // none saved: no panel

    const auto panelNode = restored.getChildWithName (dspcore::savedstate::panel);   // none saved (an older project): all false
    dspcore::savedstate::readFlags (panelNode["placed"].toString(), placed);
    dspcore::savedstate::readFlags (panelNode["removed"].toString(), removed);
    dspcore::savedstate::readFlags (panelNode["editsApplied"].toString(), editsApplied);   // none saved: the first mount applies

    for (auto& reply : appliedIn)   // a restored Device has applied for every reply so far: only a new one re-applies
        reply = replyNumber.load();
    ++hostRestores;   // after the source: an editor that sees the count move reads the new source
    loadPadsInBackground();
}

void SixteenProcessor::setPanelSource (const juce::String& source)
{
    const juce::ScopedLock lock (panelLock);
    panelText = source;
}

juce::String SixteenProcessor::panelSource() const
{
    const juce::ScopedLock lock (panelLock);
    return panelText;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SixteenProcessor();
}

bool SixteenProcessor::setToolPattern (int pad, const std::array<int, 16>& velocities)
{
    dspcore::Sequencer::Pattern steps {};   // steps 17 to 64 stay off

    for (size_t i = 0; i < velocities.size(); ++i)
        steps[i] = (uint8_t) juce::jlimit (0, 127, velocities[i]);

    return engine.setPattern (pad - 1, steps);   // under the engine's writer lock; false outside 0 to 15
}

/** The load_sample tool's host. The decode and the pointer swap run on the loader thread (serial with the restore and kit
    loads); the answer goes back to the message thread. It holds nothing of the processor, so an answer that lands after
    the processor is gone is harmless. */
sixteen::SampleHost SixteenProcessor::toolSampleHost()
{
    return { [this] (int pad, const juce::String& name, std::function<void (sixteen::SampleLoad)> done)
             {
                 loader.addJob ([this, pad, name, answerTo = std::move (done)]
                 {
                     const auto result = engine.loadFactory (pad - 1, name);   // also records the pad's source for the saved state
                     const sixteen::SampleLoad outcome { result.ok, result.reason, result.neededSeconds, result.neededSeconds,
                                                         engine.samples().secondsLeft() };
                     juce::MessageManager::callAsync ([answerTo, outcome] { answerTo (outcome); });
                 });
             },
             [this] { return engine.samples().secondsLeft(); },
             // audition_sample: the decode runs on the loader thread (Engine::audition's rule), after any pad load already queued.
             // A stop or a newer request bumps the counter, so a job still waiting then never starts its sound.
             [this] (const juce::String& name, std::function<void (sixteen::SampleAudition)> done)
             {
                 const auto request = ++auditionRequest;
                 loader.addJob ([this, name, request, answerTo = std::move (done)]
                 {
                     sixteen::SampleAudition outcome;

                     if (auditionRequest.load() == request)
                     {
                         if (auditionTestHook)
                             auditionTestHook();

                         outcome.ok = engine.audition (name);
                         // A stop that landed after the check above found an empty slot to unload: silence what just published.
                         // On this thread, so a newer request's job has not started its own sound yet.
                         if (auditionRequest.load() != request)
                             engine.stopAudition();

                         outcome.reason = outcome.ok ? juce::String() : "it could not be read";
                         outcome.seconds = engine.auditionSeconds (name);
                     }
                     else
                     {
                         outcome.ok = true;   // superseded: the tool's own generation check answers "stopped"
                     }

                     juce::MessageManager::callAsync ([answerTo, outcome] { answerTo (outcome); });
                 });
             },
             [this] { ++auditionRequest; engine.stopAudition(); } };
}

//==============================================================================
// The rack (Device component, rack tools). Message thread throughout.
namespace
{
    using dspcore::DeviceId;

    constexpr int maxPosition = 12;   // the position parameters run 1 to 12 (dsp_core/params)

    std::optional<DeviceId> rackDevice (const juce::String& kind, int slot)
    {
        if (kind == "pads" && slot == 1)               return DeviceId::pads;
        if (kind == "synth" && slot >= 1 && slot <= 3) return dspcore::synthId (slot - 1);
        if (kind == "effect" && slot >= 1 && slot <= 8) return dspcore::fxId (slot - 1);
        return std::nullopt;
    }

    /** The rack's twelve slots in order, then the master. */
    std::vector<DeviceId> rackOrder()
    {
        std::vector<DeviceId> ids { DeviceId::pads };

        for (int i = 0; i < 3; ++i) ids.push_back (dspcore::synthId (i));
        for (int i = 0; i < 8; ++i) ids.push_back (dspcore::fxId (i));

        return ids;
    }

    /** 1 for the pads, 1 to 3 for a synth, 1 to 8 for an effect. */
    int slotOf (DeviceId id)
    {
        return id == DeviceId::pads ? 1 : (int) id < (int) DeviceId::fx1 ? (int) id - (int) DeviceId::synth1 + 1 : (int) id - (int) DeviceId::fx1 + 1;
    }

    juce::String kindOf (DeviceId id)
    {
        return id == DeviceId::pads ? "pads" : id == DeviceId::master ? "master"
             : (int) id < (int) DeviceId::fx1 ? "synth" : "effect";
    }
}

int SixteenProcessor::devicePosition (const juce::String& kind, int slot) const
{
    const auto id = rackDevice (kind, slot);
    const auto* raw = id.has_value() ? apvts.getRawParameterValue (dspcore::deviceName (*id) + "_position") : nullptr;
    return raw != nullptr ? (int) std::lround (raw->load()) : 0;
}

void SixteenProcessor::setDeviceActive (const juce::String& kind, int slot, bool on)
{
    const auto id = rackDevice (kind, slot);

    if (! id.has_value())
        return;

    if (on && ! engine.isActive (*id))
    {
        int last = 0;   // a new device takes the place after the last active one (design 5a)
        bool collides = false;
        const auto mine = devicePosition (kind, slot);

        for (const auto other : rackOrder())
            if (other != *id && engine.isActive (other))
            {
                const auto there = devicePosition (kindOf (other), slotOf (other));
                last = juce::jmax (last, there);
                collides = collides || there == mine;
            }

        // A device that has been placed before keeps its place across an off and on (a panel rebuild must not reorder the rack);
        // a first activation, or a place another active device has taken, goes after the last active device.
        if ((! placed[(size_t) *id] || collides))
            if (auto* position = apvts.getParameter (dspcore::deviceName (*id) + "_position"))
            {
                position->beginChangeGesture();
                position->setValueNotifyingHost (position->convertTo0to1 ((float) juce::jlimit (1, maxPosition, last + 1)));
                position->endChangeGesture();
            }

        placed[(size_t) *id] = true;
    }

    placed[(size_t) *id] = true;   // on or off, it has had its place: switching it on again keeps it, and starting settings never repeat
    removed[(size_t) *id] = false;   // off: its Device left the panel, so the mark goes with it; on: it is back on the rack

    if (! on)   // its Device left the panel: a Device written again is a first mount, and applies its spoken edits
        editsApplied[(size_t) *id] = false;

    engine.setActive (*id, on);
}

namespace
{
    void setWithGesture (juce::RangedAudioParameter& p, float plain)
    {
        p.beginChangeGesture();
        p.setValueNotifyingHost (p.convertTo0to1 (plain));
        p.endChangeGesture();
    }
}

int SixteenProcessor::moveDevice (const juce::String& kind, int slot, int position, const juce::String& input)
{
    const auto id = rackDevice (kind, slot);

    if (! id.has_value() || ! engine.isActive (*id))
        return 0;

    if (input.isNotEmpty())
    {
        auto* choice = kind == "effect" ? dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (dspcore::deviceName (*id) + "_input")) : nullptr;
        const auto index = choice != nullptr ? choice->choices.indexOf (input) : -1;   // the exact name

        if (index < 0)
            return 0;

        if (choice->getIndex() != index)
            setWithGesture (*choice, (float) index);
    }

    std::vector<DeviceId> order;   // the active devices in rack order, without the one that moves

    for (const auto other : rackOrder())
        if (other != *id && engine.isActive (other))
            order.push_back (other);

    std::stable_sort (order.begin(), order.end(), [this] (DeviceId a, DeviceId b)
    {
        return devicePosition (kindOf (a), slotOf (a)) < devicePosition (kindOf (b), slotOf (b));
    });

    const auto place = juce::jlimit (1, (int) order.size() + 1, position);
    order.insert (order.begin() + (place - 1), *id);

    for (size_t i = 0; i < order.size(); ++i)
        if (devicePosition (kindOf (order[i]), slotOf (order[i])) != (int) i + 1)
            if (auto* p = apvts.getParameter (dspcore::deviceName (order[i]) + "_position"))
                setWithGesture (*p, (float) (i + 1));

    return place;
}

bool SixteenProcessor::removeDevice (const juce::String& kind, int slot)
{
    const auto id = rackDevice (kind, slot);

    if (! id.has_value() || ! engine.isActive (*id))
        return false;

    const auto from = devicePosition (kind, slot);
    removed[(size_t) *id] = true;
    engine.setActive (*id, false);   // spec 4: a 20 ms fade, then the node is disconnected and reset

    for (const auto other : rackOrder())   // design 5a: the devices after it move up one
        if (engine.isActive (other))
            if (const auto at = devicePosition (kindOf (other), slotOf (other)); at > from)
                if (auto* p = apvts.getParameter (dspcore::deviceName (other) + "_position"))
                    setWithGesture (*p, (float) (at - 1));

    return true;
}

bool SixteenProcessor::isDeviceRemoved (const juce::String& kind, int slot) const
{
    const auto id = rackDevice (kind, slot);
    return id.has_value() && removed[(size_t) *id].load();
}

sixteen::EffectSource SixteenProcessor::effectSource (int slot) const
{
    if (slot < 1 || slot > dspcore::numFx)
        return {};

    const auto heard = engine.effectHears (slot - 1);
    sixteen::EffectSource s;
    s.name = heard.source;
    s.silence = heard.silence;

    // The engine's names are the fx{n}_input choices: "Pads", "Synth N", "Synth N pre-filter", "Fx N", "Input".
    if (s.name == "Pads")
    {
        s.kind = "pads";
        s.slot = 1;
    }
    else if (s.name.startsWith ("Synth ") || s.name.startsWith ("Fx "))
    {
        s.kind = s.name.startsWith ("Synth ") ? "synth" : "effect";
        s.slot = s.name.fromFirstOccurrenceOf (" ", false, false).getIntValue();
        s.preFilter = s.name.endsWith ("pre-filter");
    }

    return s;
}

juce::String SixteenProcessor::unusedReason (const juce::String& parameterId) const
{
    if (! parameterId.startsWith ("fx") || ! parameterId.contains ("_p"))
        return {};

    const auto slot = parameterId.substring (2).getIntValue();
    const auto suffix = parameterId.fromFirstOccurrenceOf ("_", false, false);

    if (slot < 1 || slot > dspcore::numFx || suffix.length() != 2 || suffix[0] != 'p')
        return {};

    const auto p = suffix.getTrailingIntValue() - 1;
    const auto type = params.fx[(size_t) (slot - 1)].type->get();
    const auto used = dspcore::fxUsedSettings (type);
    const auto* kind = dspcore::findKind (type);

    if (p < 0 || p >= dspcore::numFxParams || p < used || kind == nullptr)
        return {};

    static const juce::StringArray counts { "no", "one", "two", "three", "four", "five", "six" };
    const juce::String name (kind->name);
    const auto noun = name == "EQ" ? name : name.toLowerCase();
    const auto article = juce::String ("AEIOU").containsChar (noun[0]) ? "An " : "A ";
    return article + noun + " uses " + counts[used] + " setting" + (used == 1 ? "" : "s") + "; this one does nothing.";
}

juce::StringArray SixteenProcessor::applyStartingSettings (const juce::String& kind, int slot, const juce::var& settings)
{
    juce::StringArray refused;
    const auto id = rackDevice (kind, slot);
    auto* object = settings.getDynamicObject();

    if (! id.has_value() || object == nullptr)
        return refused;

    const auto first = ! placed[(size_t) *id];   // the engine's active flag does not count: a fresh instance has synth 1 on already

    for (const auto& property : object->getProperties())
    {
        const auto key = property.name.toString();

        if (isSpokenEditKey (key))
            continue;   // applySettingChanges: these apply whenever the program changes them

        auto* parameter = apvts.getParameter (dspcore::deviceName (*id) + "_" + key);
        const auto& value = property.value;
        std::optional<float> normalised;

        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (parameter); choice != nullptr)
        {
            const auto index = value.isString() ? choice->choices.indexOf (value.toString(), true) : -1;

            if (index >= 0)
                normalised = choice->convertTo0to1 ((float) index);
        }
        else if (dynamic_cast<juce::AudioParameterBool*> (parameter) != nullptr)
        {
            if (value.isBool())
                normalised = (bool) value ? 1.0f : 0.0f;
        }
        else if (parameter != nullptr && (value.isInt() || value.isInt64() || value.isDouble()))
        {
            const auto real = (double) value;

            if (std::isfinite (real))
                normalised = parameter->convertTo0to1 ((float) real);   // the range clamps
        }

        if (! normalised.has_value())
        {
            refused.add (key);
            continue;
        }

        if (first)
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (*normalised);
            parameter->endChangeGesture();
        }
    }

    return refused;
}

juce::StringArray SixteenProcessor::applySettingChanges (const juce::String& kind, int slot, const juce::var& settings)
{
    juce::StringArray refused;
    const auto id = rackDevice (kind, slot);
    auto* object = settings.getDynamicObject();

    if (! id.has_value() || object == nullptr)
        return refused;

    const auto d = (size_t) *id;
    const auto apply = ! editsApplied[d] || writtenIn[d] > appliedIn[d];   // the first mount, or a new reply wrote it
    editsApplied[d] = true;
    appliedIn[d] = juce::jmax (appliedIn[d].load(), writtenIn[d].load());

    for (const auto* name : { "position", "input", "bypass" })
    {
        const juce::String key (name);

        if (! object->hasProperty (key))
            continue;

        const auto value = object->getProperty (key);
        const auto parameterId = dspcore::deviceName (*id) + "_" + key;
        auto* parameter = apvts.getParameter (parameterId);
        auto* choice = dynamic_cast<juce::AudioParameterChoice*> (parameter);
        juce::String canonical;

        if (key == "position" && (value.isInt() || value.isInt64() || value.isDouble())
            && std::isfinite ((double) value) && (double) value == std::floor ((double) value) && (double) value >= 1.0)
            canonical = juce::String ((int) juce::jmin (12.0, (double) value));
        else if (key == "input" && choice != nullptr && value.isString() && choice->choices.indexOf (value.toString(), true) >= 0)
            canonical = choice->choices[choice->choices.indexOf (value.toString(), true)];
        else if (key == "bypass" && parameter != nullptr && value.isBool())
            canonical = (bool) value ? "true" : "false";

        if (canonical.isEmpty())
        {
            refused.add (key);
            continue;
        }

        if (! apply)
            continue;   // checked, not applied: no new reply wrote this Device, so a person's later change stands

        if (key == "position")
            moveDevice (kind, slot, canonical.getIntValue());
        else if (key == "input" && choice->getCurrentChoiceName() != canonical)
            setWithGesture (*choice, (float) choice->choices.indexOf (canonical));
        else if (key == "bypass" && (parameter->getValue() >= 0.5f) != (canonical == "true"))
            setWithGesture (*parameter, canonical == "true" ? 1.0f : 0.0f);   // the header switch's path: the engine crossfades (spec 4)
    }

    return refused;
}

void SixteenProcessor::beginReply()  { ++replyNumber; }

void SixteenProcessor::replyWroteDevices (const juce::String& replyText)
{
    // ponytail: a text scan of `Device("kind", slot`; the parser has no per-reply statement list. A Device written with odd spacing
    // inside its first two arguments still matches; one built by an expression would not (the prompt never writes one).
    for (auto rest = replyText; rest.contains ("Device("); )
    {
        rest = rest.fromFirstOccurrenceOf ("Device(", false, false);
        const auto kind = rest.fromFirstOccurrenceOf ("\"", false, false).upToFirstOccurrenceOf ("\"", false, false);
        const auto slot = rest.fromFirstOccurrenceOf (",", false, false).trimStart().getIntValue();

        if (const auto id = rackDevice (kind, slot))
            writtenIn[(size_t) *id] = replyNumber.load();
    }
}

bool SixteenProcessor::setDeviceEffectType (int slot, const juce::String& type)
{
    if (slot < 1 || slot > 8)
        return false;

    for (const auto& row : dspcore::fxKindTable)
        if (type.equalsIgnoreCase (row.name))
        {
            // The slot already has this type: nothing to do. A second set_effect press and every Device remount (a window or project
            // reopened) come here, and must keep the person's values. A fresh instance holds EQ, whose defaults are the parameter defaults.
            if (juce::roundToInt (apvts.getRawParameterValue ("fx" + juce::String (slot) + "_type")->load()) == row.value)
                return true;

            return engine.setEffectType (slot - 1, row.value);
        }

    return false;
}

sixteen::RackHost SixteenProcessor::toolRackHost()
{
    sixteen::RackHost host;

    host.devices = [this]
    {
        std::vector<sixteen::RackDevice> rack;

        for (const auto id : rackOrder())
        {
            sixteen::RackDevice d;
            d.device = dspcore::deviceName (id);
            d.kind = kindOf (id);
            d.slot = slotOf (id);
            d.active = engine.isActive (id);
            d.position = devicePosition (d.kind, d.slot);

            if (const auto* bypass = apvts.getRawParameterValue (d.device + "_bypass"))
                d.bypass = bypass->load() > 0.5f;

            if (d.kind == "effect")
            {
                if (auto* input = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (d.device + "_input")))
                    d.input = input->getCurrentChoiceName();

                d.heard = engine.effectHears (d.slot - 1).source;   // decision 024: the routing applied, for the signal path panel

                if (const auto* type = apvts.getRawParameterValue (d.device + "_type"))
                    if (const auto* row = dspcore::findKind ((int) std::lround (type->load())))
                        d.type = row->name;
            }

            rack.push_back (std::move (d));
        }

        return rack;
    };

    host.parameters = [this] (const juce::String& device)
    {
        std::vector<juce::String> prefixes;

        if (device.isNotEmpty())
            prefixes.push_back (device == "pads" ? juce::String ("pad") : device + "_");
        else
        {
            for (const auto id : rackOrder())
                if (engine.isActive (id))
                    prefixes.push_back (id == DeviceId::pads ? juce::String ("pad") : dspcore::deviceName (id) + "_");

            prefixes.push_back ("seq_");
            prefixes.push_back ("master_");
        }

        std::vector<sixteen::RackParameter> out;

        for (auto* p : getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            {
                const auto id = ranged->getParameterID();

                if (std::any_of (prefixes.begin(), prefixes.end(), [&id] (const juce::String& prefix) { return id.startsWith (prefix); }))
                {
                    const auto range = ranged->getNormalisableRange();
                    out.push_back ({ id, ranged->getName (64), ranged->getLabel(), (double) range.start, (double) range.end,
                                     (double) ranged->convertFrom0to1 (ranged->getDefaultValue()) });   // snapped: the bridge's default
                }
            }

        return out;
    };

    if (auto* input = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("fx1_input")))
        host.fxInputs = input->choices;

    host.move = [this] (const juce::String& kind, int slot, int position, const juce::String& input) { return moveDevice (kind, slot, position, input); };
    host.remove = [this] (const juce::String& kind, int slot) { return removeDevice (kind, slot); };

    host.activate = [this] (const juce::String& kind, int slot, int position, const juce::String& effectType)
    {
        if (effectType.isNotEmpty() && ! setDeviceEffectType (slot, effectType))
            return false;

        setDeviceActive (kind, slot, true);

        if (position > 0)
            if (auto* p = apvts.getParameter (dspcore::deviceName (*rackDevice (kind, slot)) + "_position"))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (1, maxPosition, position)));
                p->endChangeGesture();
            }

        return true;
    };

    return host;
}
