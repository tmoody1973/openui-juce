#pragma once

namespace dspcore
{
    /** The sequencer's clock (spec 3.4). While the host plays and reports a ppq position it follows the host;
        otherwise an internal 64-bit sample counter at seq_tempo. Every position comes from an absolute value
        (the host's ppq, or samples since the internal origin); nothing is added up step by step.

        Audio thread: setHost() (once per block, before beginBlock), setInternal(), beginBlock(), endBlock()
        and the queries. currentBpm() may be read from any thread. */
    class Clock
    {
    public:
        void prepare (double sampleRate) noexcept;
        void reset() noexcept;

        /** The host's playhead for the coming block, as AudioPlayHead::PositionInfo reports it
            (getPpqPosition, getBpm, getIsPlaying: juce_AudioPlayHead.h:313-376). Sticky until changed. */
        void setHost (std::optional<double> ppq, std::optional<double> bpm, bool playing) noexcept DSPCORE_NONBLOCKING;

        /** seq_tempo and seq_play for the coming block. */
        void setInternal (double bpm, bool play) noexcept DSPCORE_NONBLOCKING;

        void beginBlock (int numSamples) noexcept DSPCORE_NONBLOCKING;
        void endBlock() noexcept DSPCORE_NONBLOCKING;

        bool hostMode() const noexcept { return host; }
        // Spec 3.4: "in a host whose playhead reports getIsPlaying() true, the sequencer follows getPpqPosition()
        // and getBpm() ... Otherwise it runs on an internal clock at seq_tempo, started by seq_play." So a playing
        // host plays the pattern whatever seq_play says; seq_play starts the internal clock only (ruling 1).
        bool running() const noexcept { return host || internalPlay; }

        /** A new timeline starts at this block (play or host start, host stop, or the host located backwards by
            a 16th or more): the sequencer re-finds its place from scratch. */
        bool resynced() const noexcept { return jump == Jump::restart; }

        /** The host's ppq is off from the prediction by more than a sample but this is no backwards locate
            (forward locate, jitter back by under a 16th, or a stalled ppq): the sequencer re-finds its place but
            never goes back to a step it has already played. */
        bool nudged() const noexcept { return jump == Jump::nudge; }
        double position16() const noexcept { return q0; }               // 16ths at the block's first sample

        /** Block-relative sample of a grid position: `unswung16` 16ths, moved later by `swingFraction` of a
            16th (2s - 1 for even steps, else 0). Rounded halves up, from absolute values. */
        int64_t sampleOf (double unswung16, double swingFraction) const noexcept DSPCORE_NONBLOCKING;

        /** The tempo in use (host or internal), for tempo-synced effects. Any thread. */
        double currentBpm() const noexcept { return bpmInUse.load (std::memory_order_relaxed); }

    private:
        /** A stretch of the internal timeline at one tempo: sample offset (from origin) of 16th `pos16`. */
        struct Segment
        {
            double pos16 = 0.0, offset = 0.0, t16 = 1.0, bpm = 120.0;
            double at (double q) const noexcept DSPCORE_NONBLOCKING { return offset + (q - pos16) * t16; }
        };

        const Segment& segmentFor (double q) const noexcept DSPCORE_NONBLOCKING { return q >= nextFrom ? next : cur; }
        double internalPosition() const noexcept DSPCORE_NONBLOCKING;
        void beginHost() noexcept DSPCORE_NONBLOCKING;
        void beginInternal() noexcept DSPCORE_NONBLOCKING;
        void restartInternal() noexcept DSPCORE_NONBLOCKING;

        enum class Jump { none, restart, nudge };

        double fs = 48000.0;

        std::optional<double> hostPpq, hostBpm;
        bool hostPlaying = false;
        double internalBpm = 120.0;
        bool internalPlay = false;

        bool host = false, wasHost = false, wasPlay = false, started = false;
        Jump jump = Jump::none;
        int blockLength = 0;
        int64_t now = 0, origin = 0;       // absolute samples since reset; the internal timeline's step 1
        double q0 = 0.0, hostT16 = 1.0, expectedQ0 = 0.0;
        Segment cur, next;                 // internal timeline: `next` applies from 16th `nextFrom` (spec: tempo at the next 16th)
        double nextFrom = 0.0;
        std::atomic<double> bpmInUse { 120.0 };
    };
}
