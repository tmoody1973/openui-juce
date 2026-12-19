#pragma once

#include <functional>
#include <vector>

namespace sixteen
{
    /** One point of the loudness history: seconds since the processor started, and short-term loudness (LUFS). */
    struct LoudnessPoint
    {
        double t = 0.0, lufs = 0.0;
    };

    /** What `capture_loudness` reports, as the host measured it. `integrated` (LUFS) and `truePeak` (the max since the capture
        began, dBTP) are -inf for silence; the history and loudest moments hold finite values only. */
    struct LoudnessCapture
    {
        double integrated = 0.0, truePeak = 0.0;
        std::vector<LoudnessPoint> history, loudest;
    };

    /** What the `capture_loudness` tool needs from the host, so the tool never depends on dsp_core. Optional: a null host refuses. */
    struct LoudnessHost
    {
        std::function<LoudnessCapture()> capture;
    };
}
