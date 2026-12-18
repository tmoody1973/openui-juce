#pragma once

namespace dspcore
{
    /** Spec 5 step 2: 12-bit signed, step 2^-11. q = clamp (round (x * 2048) / 2048, -1, 2047/2048).
        Values past full scale clip, as a converter would. */
    inline float quantise12 (float x) noexcept DSPCORE_NONBLOCKING
    {
        return juce::jlimit (-1.0f, 2047.0f / 2048.0f, std::round (x * 2048.0f) / 2048.0f);
    }

    /** Spec 5 step 1: zero-order hold at 26,040 Hz. A phase accumulator advances by 26040/fs per
        sample; a new input value is taken only when it wraps. No anti-alias filter, on purpose. */
    class RateHold
    {
    public:
        void prepare (double fs) noexcept
        {
            step = holdRateHz / fs;
            reset();
        }

        /** The next sample is taken, so a run never starts on stale state. */
        void reset() noexcept
        {
            phase = 1.0;
            held = 0.0f;
        }

        float process (float x) noexcept DSPCORE_NONBLOCKING
        {
            phase += step;

            if (phase >= 1.0)
            {
                phase -= std::floor (phase);   // one wrap when fs >= 26040, every sample below it
                held = x;
            }

            return held;
        }

    private:
        static constexpr double holdRateHz = 26040.0;
        double step = 1.0, phase = 1.0;
        float held = 0.0f;
    };
}
