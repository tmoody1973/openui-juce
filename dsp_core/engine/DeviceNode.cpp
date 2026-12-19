namespace dspcore
{
    namespace
    {
        constexpr double deviceNodeBypassSeconds = 0.010;   // spec 4: source bypass
        constexpr int deviceNodeRunCap = 1 << 30;
    }

    DeviceNode::BusesProperties DeviceNode::makeBuses (int ins, int outs)
    {
        BusesProperties buses;

        if (ins > 0)
            buses = buses.withInput ("In", juce::AudioChannelSet::canonicalChannelSet (ins), true);

        if (outs > 0)
            buses = buses.withOutput ("Out", juce::AudioChannelSet::canonicalChannelSet (outs), true);

        return buses;
    }

    DeviceNode::DeviceNode (Device& d, int numInputs, int numOutputs, const juce::MidiBuffer* m, const juce::String& n,
                            const juce::AudioParameterBool* b, FadeAt where)
        : juce::AudioProcessor (makeBuses (numInputs, numOutputs)),   // juce_AudioProcessor.h:77
          device (d), midi (m), name (n), bypass (b), fadeAt (where)
    {
        gain.snap (1.0f);
        bypassGain.snap (1.0f);
    }

    void DeviceNode::fadeTo (bool on, double seconds) noexcept
    {
        const auto micros = (juce::uint64) std::lround (juce::jlimit (0.0, 1.0, seconds) * 1.0e6);
        const auto next = (juce::uint64) (serial.fetch_add (1) + 1);
        wanted.store ((next << 32) | (micros << 1) | (on ? 1u : 0u));

        if (micros == 0)
            quiet.store (! on);
    }

    /** Graph's message thread, audio stopped (NodeStates::applySettings, juce_AudioProcessorGraph.cpp:431-488).
        The latency is set before the graph builds its render sequence, which sums it (cpp:1985-1990). Fades snap
        to where they are going. */
    void DeviceNode::prepareToPlay (double sampleRate, int maxBlock)
    {
        device.prepare (sampleRate, maxBlock);
        refreshLatency();
        inputLatency = fadeAt == FadeAt::input ? device.latencySamples() : 0;   // the master's L_lim: fixed after prepare
        fs = sampleRate;
        bypassSamples = (int) std::lround (deviceNodeBypassSeconds * fs);

        const auto w = wanted.load();
        followed = (juce::uint32) (w >> 32);
        gain.snap ((w & 1) != 0 ? 1.0f : 0.0f);
        bypassGain.snap (bypass != nullptr && bypass->get() ? 0.0f : 1.0f);
        silentRun = (w & 1) != 0 ? 0 : deviceNodeRunCap;
        quiet.store ((w & 1) == 0);
    }

    void DeviceNode::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer&) noexcept DSPCORE_NONBLOCKING
    {
        follow();
        const auto settled = ! gain.active() && juce::exactlyEqual (gain.value, 0.0f);

        if (fadeAt == FadeAt::input)
            applyGain (audio);

        device.process (audio, midi != nullptr ? *midi : none);

        if (fadeAt == FadeAt::output)
            applyGain (audio);

        publishQuiet (settled, audio.getNumSamples());
    }

    /** Picks up a new fadeTo() request and the bypass switch at the top of the block. */
    void DeviceNode::follow() noexcept DSPCORE_NONBLOCKING
    {
        const auto w = wanted.load();

        if (const auto s = (juce::uint32) (w >> 32); s != followed)
        {
            followed = s;
            gain.retarget ((w & 1) != 0 ? 1.0f : 0.0f, (int) std::lround ((double) ((w >> 1) & 0x7fffffffu) * 1.0e-6 * fs));
        }

        if (bypass != nullptr)
            if (const auto target = bypass->get() ? 0.0f : 1.0f; ! juce::exactlyEqual (target, bypassGain.to))
                bypassGain.retarget (target, bypassSamples);
    }

    void DeviceNode::applyGain (juce::AudioBuffer<float>& audio) noexcept DSPCORE_NONBLOCKING
    {
        const auto n = audio.getNumSamples(), channels = audio.getNumChannels();

        if (! gain.active() && ! bypassGain.active())
        {
            const auto g = gain.value * bypassGain.value;

            if (juce::exactlyEqual (g, 0.0f))
                audio.clear();
            else if (! juce::exactlyEqual (g, 1.0f))
                audio.applyGain (g);

            return;
        }

        for (int i = 0; i < n; ++i)
        {
            const auto g = gain.next() * bypassGain.next();

            for (int ch = 0; ch < channels; ++ch)
                audio.getWritePointer (ch)[i] *= g;
        }
    }

    /** Counts whole blocks that began settled at 0, so an input fade also waits out the device's latency. */
    void DeviceNode::publishQuiet (bool settledAtStart, int samples) noexcept DSPCORE_NONBLOCKING
    {
        silentRun = settledAtStart ? juce::jmin (deviceNodeRunCap, silentRun + samples) : 0;
        quiet.store (silentRun > 0 && silentRun >= inputLatency && ! juce::exactlyEqual (gain.to, 1.0f));
    }
}
