#include "SixteenProcessor.h"
#include "SixteenEditor.h"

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

SixteenProcessor::SixteenProcessor()
    : AudioProcessor (makeBuses()),
      apvts (*this, nullptr, "Parameters", makeLayout (params))
{
}

void SixteenProcessor::prepareToPlay (double, int) {}
void SixteenProcessor::releaseResources() {}

bool SixteenProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

   #if JucePlugin_IsSynth
    return layouts.getMainInputChannelSet().isDisabled();
   #else
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo();
   #endif
}

void SixteenProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
}

juce::AudioProcessorEditor* SixteenProcessor::createEditor()
{
    return new SixteenEditor (*this);
}

void SixteenProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // Saved state is the existing tree with the parameters as a child. Task 12 owns the full format.
    auto tree = state.createCopy();
    tree.addChild (apvts.copyState(), -1, nullptr);

    juce::MemoryOutputStream stream (destData, false);
    tree.writeToStream (stream);
}

void SixteenProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto restored = juce::ValueTree::readFromData (data, (size_t) sizeInBytes);

    if (! restored.hasType (stateType))
        return;

    auto parameters = restored.getChildWithName (apvts.state.getType());

    if (parameters.isValid())
    {
        apvts.replaceState (parameters.createCopy());
        restored.removeChild (parameters, nullptr);
    }

    state = restored;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SixteenProcessor();
}
