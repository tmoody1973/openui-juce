#pragma once

namespace dspcore
{
    /** The shape of every switching fade (spec Amendment 11, replacing "linear"): 0.5 - 0.5 cos (pi x), x in 0 ... 1.
        Its slope is 0 at both ends, so a fade starts and stops without the slope step a straight line has.
        Measured against the C1 detector on a -6 dBFS 440 Hz sine, a 10 ms linear fade-out reads -73.9 dBFS
        and this shape -109.7. x outside 0 ... 1 is clamped. */
    inline float raisedCosine (float x) noexcept DSPCORE_NONBLOCKING
    {
        if (x <= 0.0f) return 0.0f;
        if (x >= 1.0f) return 1.0f;
        return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * x);
    }
}
