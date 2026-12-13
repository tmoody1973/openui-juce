namespace dspcore
{
    DeviceNode::BusesProperties DeviceNode::makeBuses (int ins, int outs)
    {
        BusesProperties buses;

        if (ins > 0)
            buses = buses.withInput ("In", juce::AudioChannelSet::canonicalChannelSet (ins), true);

        if (outs > 0)
            buses = buses.withOutput ("Out", juce::AudioChannelSet::canonicalChannelSet (outs), true);

        return buses;
    }

    DeviceNode::DeviceNode (Device& d, int numInputs, int numOutputs, const juce::MidiBuffer* m, const juce::String& n)
        : juce::AudioProcessor (makeBuses (numInputs, numOutputs)),   // juce_AudioProcessor.h:77
          device (d), midi (m), name (n)
    {
    }

    /** Graph's message thread, audio stopped (NodeStates::applySettings, juce_AudioProcessorGraph.cpp:431-488).
        The latency is set before the graph builds its render sequence, which sums it (cpp:1985-1990). */
    void DeviceNode::prepareToPlay (double sampleRate, int maxBlock)
    {
        device.prepare (sampleRate, maxBlock);
        setLatencySamples (device.latencySamples());   // juce_AudioProcessor.h:853
    }

    void DeviceNode::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer&) noexcept DSPCORE_NONBLOCKING
    {
        render (audio);
    }

    void DeviceNode::render (juce::AudioBuffer<float>& audio) noexcept DSPCORE_NONBLOCKING
    {
        device.process (audio, midi != nullptr ? *midi : none);
    }
}
