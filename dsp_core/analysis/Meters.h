#pragma once

namespace dspcore
{
    /** Audio side of the RMS meter (spec 3.6): a 300 ms rectangular window of squares per channel, a running
        sum recomputed exactly each time the ring wraps (O(1) amortised, no drift). */
    class RmsWindow
    {
    public:
        void prepare (double sampleRate);
        void reset() noexcept;

        void push (int channel, float x) noexcept DSPCORE_NONBLOCKING;

        /** Mean square over the window. */
        double meanSquare (int channel) const noexcept DSPCORE_NONBLOCKING;

        static constexpr double windowSeconds = 0.300;

    private:
        std::array<std::vector<float>, 2> squares;
        std::array<double, 2> sums {};
        std::array<int, 2> positions {};
    };

    /** Message side of the sample-peak meter (spec 3.6): attack instant, release 20 dB in 1.7 s, linear in dB. */
    class PeakBallistics
    {
    public:
        static constexpr double releaseDbPerSecond = 20.0 / 1.7;
        static constexpr double floorDb = -200.0;

        void reset() noexcept { displayDb = floorDb; }

        /** `blockPeak` is the largest |x| since the last update, `elapsedSeconds` the audio time since then. */
        double update (float blockPeak, double elapsedSeconds) noexcept;

        double value() const noexcept { return displayDb; }

    private:
        double displayDb = floorDb;
    };

    /** dB of a gain or a power, with silence reported as PeakBallistics::floorDb (never -inf). */
    inline double meterGainToDb (double gain) noexcept { return gain > 0.0 ? juce::jmax (PeakBallistics::floorDb, 20.0 * std::log10 (gain)) : PeakBallistics::floorDb; }
    inline double meterPowerToDb (double power) noexcept { return power > 0.0 ? juce::jmax (PeakBallistics::floorDb, 10.0 * std::log10 (power)) : PeakBallistics::floorDb; }
}
