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
    /** A factory sound by manifest name, from the embedded kit ("kick_deep" is resource "kick_deep_wav"). */
    dspcore::Engine::FactorySound sixteenKitSound (const juce::String& name)
    {
        int size = 0;
        const auto* data = SixteenKitData::getNamedResource ((name + "_wav").toRawUTF8(), size);
        return { data, (size_t) juce::jmax (0, size) };
    }
}

SixteenProcessor::SixteenProcessor()
    : AudioProcessor (makeBuses()),
      apvts (*this, nullptr, dspcore::savedstate::params, makeLayout (params)),
      engine (params, JucePlugin_IsSynth == 0, sixteenKitSound)
{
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

/** Message thread: frees retired sample buffers. */
void SixteenProcessor::timerCallback()
{
    engine.samples().collectGarbage();
}

void SixteenProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (engine.latencySamples());
}

void SixteenProcessor::releaseResources()
{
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
    the engine's writer lock, so it never sees half of a restore. */
void SixteenProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree tree;

    {
        const juce::ScopedLock lock (engine.writerLock());
        tree = engine.saveState();
        tree.addChild (apvts.copyState(), -1, nullptr);
    }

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

    loadPadsInBackground();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SixteenProcessor();
}
