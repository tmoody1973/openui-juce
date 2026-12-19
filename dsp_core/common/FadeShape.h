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

    /** A raised-cosine fade of exactly `length` samples: sample k (0-based) is
        from + (to - from) shape((k + 1)/length), so the last one is exactly `to`. Counted in integers. */
    struct Fade
    {
        float value = 0.0f, from = 0.0f, to = 0.0f;
        int length = 0, position = 0;

        void snap (float v) noexcept { value = from = to = v; length = position = 0; }
        bool active() const noexcept { return position < length; }

        void retarget (float target, int samples) noexcept DSPCORE_NONBLOCKING
        {
            from = value;
            to = target;
            length = samples;
            position = 0;

            if (samples <= 0)
                value = to;
        }

        float next() noexcept DSPCORE_NONBLOCKING
        {
            if (position < length)
            {
                ++position;
                value = position == length ? to : from + (to - from) * raisedCosine ((float) ((double) position / (double) length));
            }

            return value;
        }
    };
}
