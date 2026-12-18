#pragma once

namespace dspcore
{
    enum class Standard { ebuR128, atscA85 };

    struct LoudnessPeak
    {
        double seconds = 0.0, lufs = 0.0;   // time since the capture was reset, at the end of the 3 s window
    };

    /** What `capture_loudness` returns (spec 3.6). Loudness values are LUFS; -inf means silence. */
    struct LoudnessReport
    {
        Standard standard = Standard::ebuR128;
        double integrated = 0.0, maxTruePeakDb = 0.0, maxMomentary = 0.0, maxShortTerm = 0.0;
        std::vector<LoudnessPeak> loudest;   // up to five short-term peaks at least 3 s apart, loudest first
        double target = 0.0, tolerance = 0.0, truePeakLimit = 0.0, suggestedGainDb = 0.0;
        bool pass = false;
    };

    /** Message-thread loudness (spec 3.6 and Amendment 10, Rec. ITU-R BS.1770-5 eq. 2-5). Fed one value per 10 ms
        sub-block: the sum over channels of the K-weighted mean square (weights L = R = 1), and its true peak.
        Momentary = the last 40 sub-blocks (400 ms), advancing every 10 ms. Every 10 sub-blocks make one 100 ms
        block (their mean): short-term = the last 30 blocks, and integrated uses the 400 ms gating blocks (4 blocks,
        75 % overlap) on that 100 ms grid since resetCapture(), gated at -70 LUFS absolute and 10 LU below the
        absolute-gated loudness. Values before the reset count as silence. Fixed storage after prepare(). */
    class LoudnessMeter
    {
    public:
        static constexpr int historyLength = 36000;   // 1 h of short-term values, every 100 ms

        /** Allocates the history (36,000 values) and reserves 1 h of gating blocks. */
        void prepare();
        void resetCapture();

        void addSubBlock (double channelSumPower, float truePeak);   // one 10 ms sub-block

        double momentary() const noexcept;
        double shortTerm() const noexcept { return lufs (windowMean (30)); }
        double integrated() const noexcept { return integratedLufs; }
        double maxTruePeakDb() const noexcept { return peakDb (maxTruePeak); }    // since resetCapture()
        double blockTruePeakDb() const noexcept { return peakDb (lastTruePeak); }  // the latest 100 ms block

        LoudnessReport capture (Standard) const;

        /** -0.691 + 10 log10(power); -inf for zero power (BS.1770-5 eq. 2). */
        static double lufs (double power) noexcept;

        /** 20 log10(peak); -inf for zero. */
        static double peakDb (float peak) noexcept;

        /** Gated loudness of 400 ms gating-block powers (BS.1770-5 eq. 5, two-stage gate). */
        static double gatedLoudness (std::span<const double> blockPowers);

        /** Pass/fail and suggested gain (spec 3.6): gain = target - integrated, lowered so true peak + gain <= limit. */
        static LoudnessReport makeReport (Standard, double integrated, double maxTruePeakDb, double maxMomentary,
                                          double maxShortTerm, std::vector<LoudnessPeak> loudest);

        /** Up to five greedy maxima of `values` (oldest first, value n at (n + 1) x 0.1 s) at least 3 s apart. */
        static std::vector<LoudnessPeak> loudestMoments (std::span<const double> values, int64_t firstIndex);

        static constexpr int subBlocksPerBlock = 10, momentarySubBlocks = 40;

    private:
        void addBlock (double channelSumPower, float truePeak);   // one 100 ms block: short-term and gating
        double windowMean (int blocks) const noexcept;

        std::array<double, momentarySubBlocks> recentSub {};   // ring of the last 40 sub-block powers
        int subPos = 0, subFill = 0;
        int64_t subBlocksSinceReset = 0;
        double subSum = 0.0;
        float subPeak = 0.0f;

        std::array<double, 30> recent {};   // ring of the last 30 block powers
        int recentPos = 0;
        int64_t blocksSinceReset = 0;
        std::vector<double> gating, history;
        double integratedLufs = 0.0, maxMomentaryLufs = 0.0, maxShortTermLufs = 0.0;
        float maxTruePeak = 0.0f, lastTruePeak = 0.0f;
    };
}
