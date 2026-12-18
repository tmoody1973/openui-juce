#pragma once

namespace dspcore
{
    /** Spec 2.2: splits the host's MIDI between the pads and the three synths. Note on and note off only;
        every event keeps its sample offset. A note-off for "every active synth" goes to all three synths, so a
        synth taken out of the rack while a note is held still releases it (an orphan note-off is ignored by
        the synth's voice picker). Audio thread: route(); message thread: prepare(). */
    class MidiRouter
    {
    public:
        // ponytail: fixed ceiling per destination per block; events past it are dropped, raise if a host floods.
        static constexpr int maxEvents = 1024;

        void prepare();

        /** Routes the events of `in` in [start, start + length), shifted so `start` becomes sample 0.
            `activeSynths[i]` is whether synth i + 1 is in the rack. */
        void route (const juce::MidiBuffer& in, int start, int length,
                    const std::array<bool, numSynths>& activeSynths) noexcept DSPCORE_NONBLOCKING;

        /** Like route(), but keeps what is already routed this block: the engine routes its posted notes first,
            then the host's events. Each destination's event ceiling counts both. */
        void routeMore (const juce::MidiBuffer& in, int start, int length,
                        const std::array<bool, numSynths>& activeSynths) noexcept DSPCORE_NONBLOCKING;

        const juce::MidiBuffer& pads() const noexcept { return padsOut; }
        const juce::MidiBuffer& synth (int index) const noexcept { return synthOut[(size_t) index]; }   // 0-based

    private:
        void add (int destination, const juce::MidiMessageMetadata& event, int sample) noexcept DSPCORE_NONBLOCKING;

        juce::MidiBuffer padsOut;
        std::array<juce::MidiBuffer, numSynths> synthOut;
        std::array<int, numSynths + 1> counts {};   // events added this block: synths 0-2, pads 3
    };
}
