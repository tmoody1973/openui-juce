#pragma once

#include <deque>

namespace dspcore
{
    /** The session's short-term loudness over time, for capture_loudness's chart and loudest moments (design S7). Message thread
        only: the processor's analysis drain adds the readout's short-term loudness after each read. Not saved state.

        Bounded: at most one point per `interval` seconds (short-term is a 3 s window, so one a second loses nothing a chart
        shows), and at most `capacity` points (1 h, the length of dsp-spec 3.6's history); past that the oldest go. Silence
        (-inf) and NaN are skipped, as LoudnessMeter::loudestMoments skips them: neither is a number a chart or JSON holds. */
    class LoudnessHistory
    {
    public:
        struct Point
        {
            double seconds = 0.0;
            float lufs = 0.0f;
        };

        static constexpr double interval = 1.0;
        static constexpr int capacity = 3600;
        static constexpr double peakSpacing = 3.0;   // dsp-spec 3.6: loudest moments at least 3 s apart

        void add (double seconds, float shortTermLufs);
        void clear() { kept.clear(); }

        /** Oldest first. */
        std::vector<Point> points() const { return { kept.begin(), kept.end() }; }

        /** Up to `n` greedy maxima at least `peakSpacing` apart (loudest picked first), returned in time order. */
        std::vector<Point> loudest (int n) const;

    private:
        std::deque<Point> kept;
    };
}
