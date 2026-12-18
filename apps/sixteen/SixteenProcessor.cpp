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
            DBG ("Sixteen: " << failure);
    });
}

/** Message thread, every tick: frees retired sample buffers, drains the analysis tap (so meters and loudness
    advance with no editor open) and forwards the 26 s limit switch to the sample store. */
void SixteenProcessor::timerCallback()
{
    engine.samples().collectGarbage();
    drainAnalysis();
    applyPadsCap();
}

void SixteenProcessor::drainAnalysis()
{
    // Engine::prepare and releaseResources hold writerLock() around AnalysisTap::prepare (via graph.prepareToPlay), and
    // the audio thread never takes it. Try, never block: a busy tick (a re-prepare in progress) is skipped.
    const juce::ScopedTryLock tryLock (engine.writerLock());

    if (tryLock.isLocked() && tapPrepared.load())
        latest = engine.analysis().read();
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
    setLatencySamples (engine.latencySamples());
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
