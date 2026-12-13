#pragma once

namespace dspcore::fxmap
{
    /** The three p-value curves of spec 3.3.x: p is the slot's smoothed 0..1 value. */
    inline float linear (float p, float lo, float hi) noexcept DSPCORE_NONBLOCKING { return lo + p * (hi - lo); }

    /** "log": lo at p = 0, hi at p = 1, equal ratios for equal steps. */
    inline float logarithmic (float p, float lo, float hi) noexcept DSPCORE_NONBLOCKING { return lo * std::pow (hi / lo, p); }

    /** "mid m": a power curve that gives m at p = 0.5 (the skew-for-centre rule of juce::NormalisableRange,
        juce_NormalisableRange.h:216 and :170, written out so no std::function is touched on the audio thread). */
    inline float skewedMid (float p, float lo, float hi, float mid) noexcept DSPCORE_NONBLOCKING
    {
        const auto skew = std::log (0.5f) / std::log ((mid - lo) / (hi - lo));
        return lo + (hi - lo) * std::pow (p, 1.0f / skew);
    }

    /** A 5-step choice (p4 of the delay): step = round(4 p), the way a choice parameter quantises. */
    inline int steps5 (float p) noexcept DSPCORE_NONBLOCKING { return juce::jlimit (0, 4, juce::roundToInt (p * 4.0f)); }
}
