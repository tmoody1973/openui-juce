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

SixteenProcessor::SixteenProcessor() : AudioProcessor (makeBuses()) {}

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
    juce::MemoryOutputStream stream (destData, false);
    state.writeToStream (stream);
}

void SixteenProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto restored = juce::ValueTree::readFromData (data, (size_t) sizeInBytes);

    if (restored.hasType (stateType))
        state = restored;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SixteenProcessor();
}
