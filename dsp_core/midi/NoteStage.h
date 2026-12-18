#pragma once

namespace dspcore
{
    /** Design 6.4: the note-processing stage between the router and one synth. Milestone 6 passes every event
        through unchanged, sample-accurate, into a buffer reserved at prepare. An arpeggiator, scale lock or
        chord memory later becomes a step here. */
    class NoteStage
    {
    public:
        /** Message thread. */
        void prepare() { out.ensureSize ((size_t) MidiRouter::maxEvents * 16); }   // a 3-byte event takes 9 bytes

        /** Audio thread. `in` holds at most MidiRouter::maxEvents events, so `out` never grows. */
        const juce::MidiBuffer& process (const juce::MidiBuffer& in) noexcept DSPCORE_NONBLOCKING
        {
            out.clear();

            for (const auto event : in)
                out.addEvent (event.data, event.numBytes, event.samplePosition);

            return out;
        }

        /** The buffer process() fills; its address never changes. */
        const juce::MidiBuffer& output() const noexcept { return out; }

    private:
        juce::MidiBuffer out;
    };
}
