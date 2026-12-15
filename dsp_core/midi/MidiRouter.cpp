namespace dspcore
{
    namespace
    {
        constexpr int routerFirstPadNote = 36, routerLastPadNote = 51;
        constexpr int routerPads = numSynths;   // destination index of the pads; 0-2 are the synths

        /** Spec 2.2 for one note: the pads (routerPads), one synth (0-2), every active synth (-1), or nowhere (-2). */
        int routerDestination (int channel, int note) noexcept DSPCORE_NONBLOCKING
        {
            if (channel >= 2 && channel <= 4)
                return channel - 2;

            if (note >= routerFirstPadNote && note <= routerLastPadNote)
                return routerPads;

            return channel == 10 ? -2 : -1;
        }
    }

    void MidiRouter::prepare()
    {
        padsOut.ensureSize ((size_t) maxEvents * 16);   // a 3-byte event takes 9 bytes (juce_MidiBuffer.cpp)

        for (auto& b : synthOut)
            b.ensureSize ((size_t) maxEvents * 16);
    }

    void MidiRouter::route (const juce::MidiBuffer& in, int start, int length,
                            const std::array<bool, numSynths>& activeSynths) noexcept DSPCORE_NONBLOCKING
    {
        padsOut.clear();

        for (auto& b : synthOut)
            b.clear();

        counts = {};
        routeMore (in, start, length, activeSynths);
    }

    void MidiRouter::routeMore (const juce::MidiBuffer& in, int start, int length,
                                const std::array<bool, numSynths>& activeSynths) noexcept DSPCORE_NONBLOCKING
    {
        for (const auto event : in)
        {
            const auto sample = event.samplePosition - start;
            const auto status = event.numBytes >= 3 ? event.data[0] & 0xF0 : 0;

            if (sample < 0 || sample >= length || (status != 0x90 && status != 0x80))
                continue;

            const auto noteOn = status == 0x90 && event.data[2] > 0;
            const auto destination = routerDestination ((event.data[0] & 0x0F) + 1, event.data[1]);

            if (destination >= 0)
                add (destination, event, sample);
            else if (destination == -1)
                for (int s = 0; s < numSynths; ++s)
                    if (activeSynths[(size_t) s] || ! noteOn)   // a note-off reaches every synth
                        add (s, event, sample);
        }
    }

    void MidiRouter::add (int destination, const juce::MidiMessageMetadata& event, int sample) noexcept DSPCORE_NONBLOCKING
    {
        auto& count = counts[(size_t) destination];

        if (count >= maxEvents)
            return;

        ++count;
        auto& out = destination == routerPads ? padsOut : synthOut[(size_t) destination];
        out.addEvent (event.data, event.numBytes, sample);   // within the size reserved in prepare(): no allocation
    }
}
