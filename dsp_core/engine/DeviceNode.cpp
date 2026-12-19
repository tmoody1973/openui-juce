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
        if (resetWanted.exchange (false))
            device.reset();

        follow();
        const auto settled = ! gain.active() && juce::exactlyEqual (gain.value, 0.0f);
        const auto& events = midi != nullptr ? *midi : none;
        int silentAtEnd = 0;

        if (fadeAt == FadeAt::input)
        {
            silentAtEnd = applyGain (audio, 0);
            device.process (audio, events);
        }
        else if (fadeAt == FadeAt::output)
        {
            device.process (audio, events);
            silentAtEnd = applyGain (audio, 0);
        }
        else
        {
            juce::AudioBuffer<float> main (audio.getArrayOfWritePointers(), 2, audio.getNumSamples());   // refers, no allocation
            device.process (main, events);

            for (int ch = 0; ch < 2; ++ch)
                audio.copyFrom (ch + 2, 0, audio, ch, 0, audio.getNumSamples());

            silentAtEnd = applyGain (audio, 2);
        }

        publishQuiet (settled, silentAtEnd);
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

    /** Channels from `firstChannel` on. Returns how many samples at the end of the block had the switching gain
        settled at exactly 0 (the bypass gain is not counted: a bypassed device is still wired). */
    int DeviceNode::applyGain (juce::AudioBuffer<float>& audio, int firstChannel) noexcept DSPCORE_NONBLOCKING
    {
        const auto n = audio.getNumSamples(), channels = audio.getNumChannels();
        const auto settledAtZero = [this] { return ! gain.active() && juce::exactlyEqual (gain.value, 0.0f); };

        if (! gain.active() && ! bypassGain.active())
        {
            const auto g = gain.value * bypassGain.value;

            for (int ch = firstChannel; ch < channels; ++ch)
            {
                if (juce::exactlyEqual (g, 0.0f))
                    audio.clear (ch, 0, n);
                else if (! juce::exactlyEqual (g, 1.0f))
                    audio.applyGain (ch, 0, n, g);
            }

            return settledAtZero() ? n : 0;
        }

        int zeroFrom = settledAtZero() ? 0 : n;

        for (int i = 0; i < n; ++i)
        {
            const auto g = gain.next() * bypassGain.next();

            if (zeroFrom == n && settledAtZero())
                zeroFrom = i;   // this sample's gain is the fade's last, exactly 0

            for (int ch = firstChannel; ch < channels; ++ch)
                audio.getWritePointer (ch)[i] *= g;
        }

        return n - zeroFrom;
    }

    /** Counts the samples since the switching gain settled at 0, from inside the block where its fade ended, so a
        dip costs no extra block; an input fade also waits out the device's latency (the master's L_lim). */
    void DeviceNode::publishQuiet (bool settledAtStart, int silentAtEnd) noexcept DSPCORE_NONBLOCKING
    {
        silentRun = silentAtEnd == 0 ? 0 : juce::jmin (deviceNodeRunCap, (settledAtStart ? silentRun : 0) + silentAtEnd);
        quiet.store (silentRun > 0 && silentRun >= inputLatency && ! juce::exactlyEqual (gain.to, 1.0f));
    }
}
