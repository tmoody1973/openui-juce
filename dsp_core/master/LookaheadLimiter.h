#pragma once

namespace dspcore
{
    /** L_lim = round(0.0015 x fs) (spec 1, 3.5): 66, 72, 132, 144, 265, 288 at the six rates. */
    inline int lookaheadSamples (double sampleRate) noexcept { return (int) std::lround (0.0015 * sampleRate); }

    /** Master limiter (spec 3.5), our own code. Stereo, linked.

        Per sample m: w[m] = max |x| over x[m - L .. m] (both channels, a monotonic queue in a fixed ring: O(1)
        amortised, no scan); s[m] = min(1, C / w[m]); B[m] = mean of s[m - L .. m] (a box of L + 1, so a step in s
        becomes a linear ramp across the lookahead); g[m] follows B down at once and up with a 100 ms exponential
        release. Output y[m] = x[m - L] x g[m]. Every term of B[m] covers x[m - L], so g[m] <= C / |x[m - L]|:
        no output sample is above the ceiling. Off: the delay still runs and g is faded out over 10 ms. */
    class LookaheadLimiter
    {
    public:
        void prepare (double sampleRate);
        void reset() noexcept;

        /** Audio thread: a change starts the 10 ms crossfade; `immediately` snaps (prepare, reset). */
        void setEnabled (bool on, bool immediately = false) noexcept DSPCORE_NONBLOCKING;

        void process (juce::AudioBuffer<float>& audio) noexcept DSPCORE_NONBLOCKING;

        int latencySamples() const noexcept { return lookahead; }

        static constexpr double ceilingDb = -1.0;

    private:
        struct MaxQueue   // sliding-window maximum over the last `window` samples; capacity fixed in prepare()
        {
            std::vector<float> value;
            std::vector<int64_t> index;
            int head = 0, count = 0;

            void clear() noexcept { head = count = 0; }
            float push (int64_t i, float v, int window) noexcept DSPCORE_NONBLOCKING;
        };

        float nextGain (float peak) noexcept DSPCORE_NONBLOCKING;
        float nextMix() noexcept DSPCORE_NONBLOCKING;
        void resumBox() noexcept DSPCORE_NONBLOCKING;

        int lookahead = 0, fadeLength = 1, fadePosition = 0;
        float ceiling = 0.0f, release = 0.0f, gain = 1.0f, mix = 1.0f, mixFrom = 1.0f, mixTo = 1.0f;
        bool enabled = true;
        int64_t sampleIndex = 0;
        MaxQueue window;
        std::vector<float> boxRing;                  // the last L + 1 values of s
        double boxSum = 0.0;
        int boxPos = 0, delayPos = 0;
        std::array<std::vector<float>, 2> delay;     // L samples per channel
    };
}
