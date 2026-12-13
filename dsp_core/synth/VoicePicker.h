#pragma once

namespace dspcore
{
    /** Chooses which of the synth's 8 voices plays a note (spec 3.2). Poly mode only: prefers a fully idle
        voice; with none, picks the oldest voice (held or releasing) and reports a steal. The device starts
        the new note on that voice through its 3 ms fade. mono and legato are an enum value and an empty
        branch in Milestone 6 (design 6.4). The device tells the picker when a voice has finished. */
    class VoicePicker
    {
    public:
        static constexpr int numVoices = 8;
        enum class Mode { poly, mono, legato };

        void reset() noexcept DSPCORE_NONBLOCKING
        {
            slots = {};
            glides = {};
            counter = 0;
            stole = false;
        }

        /** The voice for a new note. stoleLast() says whether it was still sounding. */
        int noteOn (int note) noexcept DSPCORE_NONBLOCKING
        {
            jassert (mode == Mode::poly);   // mono and legato are empty branches in Milestone 6
            int pick = -1;
            stole = false;

            for (int i = 0; i < numVoices && pick < 0; ++i)
                if (slots[(size_t) i].state == State::idle)
                    pick = i;

            if (pick < 0)
            {
                stole = true;
                pick = 0;

                for (int i = 1; i < numVoices; ++i)
                    if (slots[(size_t) i].order < slots[(size_t) pick].order)
                        pick = i;
            }

            slots[(size_t) pick] = { note, ++counter, State::held };
            return pick;
        }

        /** The oldest held voice playing this note, now releasing; -1 when there is none. */
        int noteOff (int note) noexcept DSPCORE_NONBLOCKING
        {
            int pick = -1;

            for (int i = 0; i < numVoices; ++i)
            {
                const auto& s = slots[(size_t) i];

                if (s.state == State::held && s.note == note && (pick < 0 || s.order < slots[(size_t) pick].order))
                    pick = i;
            }

            if (pick >= 0)
                slots[(size_t) pick].state = State::releasing;

            return pick;
        }

        void voiceFinished (int voice) noexcept DSPCORE_NONBLOCKING { slots[(size_t) voice] = {}; }

        bool stoleLast() const noexcept { return stole; }
        bool isIdle (int voice) const noexcept { return slots[(size_t) voice].state == State::idle; }
        int noteOf (int voice) const noexcept { return slots[(size_t) voice].note; }

        /** Per-voice glide state (design 6.4). Unused in Milestone 6: mono and legato are empty branches, so
            nothing reads or writes it yet. */
        struct Glide { float fromSemitones = 0.0f; float seconds = 0.0f; bool gliding = false; };

        Glide& glide (int voice) noexcept { return glides[(size_t) voice]; }
        const Glide& glide (int voice) const noexcept { return glides[(size_t) voice]; }

        Mode mode = Mode::poly;

    private:
        enum class State { idle, held, releasing };
        struct Slot { int note = -1; uint64_t order = 0; State state = State::idle; };

        std::array<Slot, numVoices> slots {};
        std::array<Glide, numVoices> glides {};
        uint64_t counter = 0;
        bool stole = false;
    };
}
