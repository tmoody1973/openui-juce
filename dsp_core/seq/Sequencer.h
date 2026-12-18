#pragma once

namespace dspcore
{
    /** One trigger from the sequencer: a pattern step (`step` = pattern index, 0-based) or a note repeat
        (`step` = -1). `sample` is block-relative; it may lie before the caller's current position only
        after a host jitter, and is then played at once. */
    struct SeqEvent
    {
        int sample = 0, pad = 0, velocity = 0, step = -1;
    };

    /** The step sequencer and note repeat of the pads device (spec 3.4). Patterns arrive from the message
        thread through one latest-wins slot per pad; parameters are read through atomics once per block. */
    class Sequencer
    {
    public:
        static constexpr int maxSteps = 64;
        using Pattern = std::array<uint8_t, maxSteps>;

        explicit Sequencer (const SeqRefs& refs);

        void prepare (double sampleRate);
        void reset() noexcept;

        /** Message thread (one writer). Velocities 0-127, 0 = off. Never refused and never lost, whether or not
            audio runs: the audio thread takes the latest pattern per pad at its next block. False only for a
            pad outside 0-15. */
        bool setPattern (int pad, const Pattern& velocities);

        /** Message thread: the last pattern given to setPattern, for saved state. */
        const Pattern& storedPattern (int pad) const noexcept { return stored[(size_t) pad]; }

        Clock& clock() noexcept { return clk; }
        double currentBpm() const noexcept { return clk.currentBpm(); }

        // Audio thread, in this order per block: beginBlock, next/press/release in time order, endBlock.
        void beginBlock (int numSamples) noexcept DSPCORE_NONBLOCKING;
        bool next (int toSample, SeqEvent& out) noexcept DSPCORE_NONBLOCKING;   // next event before `toSample`
        void endBlock() noexcept DSPCORE_NONBLOCKING;

        /** A pad held (mouse, key or MIDI) at block-relative `sample`; release ends it. 0-based pad. */
        void press (int pad, int velocity, int sample) noexcept DSPCORE_NONBLOCKING;
        void release (int pad) noexcept DSPCORE_NONBLOCKING;

    private:
        /** One pad's pattern handoff: a triple buffer. Latest write wins, nothing is refused, no retry timer is
            needed and it works while the audio thread is stopped (ruling 2e). */
        struct PatternSlot
        {
            static constexpr int fresh = 4;   // flag on `middle`: a pattern the reader has not taken
            std::array<Pattern, 3> buffers {};
            std::atomic<int> middle { 1 };    // index of the hand-over buffer, | fresh
            int back = 0, front = 2;          // writer's and reader's own buffers
        };

        /** A value that changes only at multiples of `period` 16ths (swing: a pair, length: a bar). */
        struct Latched
        {
            double cur = 0.0, next = 0.0;
            int64_t from = 0;
            double at (int64_t q) const noexcept DSPCORE_NONBLOCKING { return q >= from ? next : cur; }
            void set (double value, double position16, int64_t period) noexcept DSPCORE_NONBLOCKING;
            void snap (double value) noexcept DSPCORE_NONBLOCKING;
        };

        void drainPatterns() noexcept DSPCORE_NONBLOCKING;
        void readParams() noexcept DSPCORE_NONBLOCKING;
        enum class Find { no, fresh, keepAhead };   // keepAhead: never move a pointer back to a played position
        void findPointers (Find steps, Find lines) noexcept DSPCORE_NONBLOCKING;
        int64_t stepSample (int64_t step) const noexcept DSPCORE_NONBLOCKING;
        int64_t lineSample (int64_t line) const noexcept DSPCORE_NONBLOCKING;
        bool nextStepEvent (int64_t at, SeqEvent& out) noexcept DSPCORE_NONBLOCKING;
        bool nextLineEvent (int64_t at, SeqEvent& out) noexcept DSPCORE_NONBLOCKING;

        SeqRefs refs;
        Clock clk;

        std::array<PatternSlot, numPads> slots;
        std::array<Pattern, numPads> patterns {}, stored {};   // audio thread's copy; message thread's copy

        Latched swing, length;
        int rate = 0;                       // seq_repeat index, 0 = off
        int64_t nextStep = 0, nextLine = 0; // the next pattern step and repeat line not yet played
        int stepPad = 0, linePad = 0;       // the next pad to look at within that step or line

        std::array<bool, numPads> held {};
        std::array<int, numPads> heldVelocity {};
        std::array<int64_t, numPads> pressedAt {};   // the clock's absolute sample of the press
        int64_t blockStart = 0;            // absolute sample of this block's first sample
        int blockLength = 0;
    };
}
