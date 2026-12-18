#pragma once

namespace dspcore
{
    /** Samples per 16th note (spec 3.4): T16 = fs x 60 / (BPM x 4). */
    inline double seqT16 (double fs, double bpm) noexcept DSPCORE_NONBLOCKING { return fs * 60.0 / (bpm * 4.0); }

    /** Round to the nearest sample, halves up (spec 3.4). */
    inline int64_t seqRoundHalfUp (double x) noexcept DSPCORE_NONBLOCKING { return (int64_t) std::floor (x + 0.5); }

    /** Spec 3.4: onset(step k, 1-based) = round((k - 1) x T16 + (k even ? (2s - 1) x T16 : 0)) + start. */
    inline int64_t swingOnset (int64_t step1Based, double fs, double bpm, double swingPct, int64_t start) noexcept DSPCORE_NONBLOCKING
    {
        const auto t16 = seqT16 (fs, bpm);
        const auto offset = (2.0 * (swingPct / 100.0) - 1.0) * t16;
        return seqRoundHalfUp ((double) (step1Based - 1) * t16 + (step1Based % 2 == 0 ? offset : 0.0)) + start;
    }
}
