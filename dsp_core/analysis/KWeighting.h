#pragma once

namespace dspcore
{
    /** One normalised biquad (a0 = 1): y = b0 x + b1 x1 + b2 x2 - a1 y1 - a2 y2 (BS.1770-5, Fig. 3). */
    struct KBiquadCoefficients
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    };

    struct KWeightingCoefficients
    {
        KBiquadCoefficients shelf, highPass;   // stage 1 (head), stage 2 (RLB high-pass)
    };

    /** BS.1770 K-weighting (spec 3.6). At 48 kHz the published coefficients (Rec. ITU-R BS.1770-5 (11/2023),
        Annex 1, Table 1 p. 4 and Table 2 p. 5), exactly. At other rates the bilinear transform of the analog
        prototype; derive() is that path at any rate (test A3 runs it at 48 kHz against the table). */
    class KWeighting
    {
    public:
        static KWeightingCoefficients coefficientsFor (double sampleRate) noexcept;
        static KWeightingCoefficients table48k() noexcept;
        static KWeightingCoefficients derive (double sampleRate) noexcept;

        void prepare (const KWeightingCoefficients& c) noexcept { coeffs = c; reset(); }
        void reset() noexcept DSPCORE_NONBLOCKING { state = {}; }

        /** Filters one sample of `channel` (0 or 1) through both stages, in double. */
        double process (int channel, double x) noexcept DSPCORE_NONBLOCKING;

    private:
        struct Stage { double s1 = 0.0, s2 = 0.0; };   // transposed direct form II

        static double runStage (const KBiquadCoefficients&, Stage&, double x) noexcept DSPCORE_NONBLOCKING;

        KWeightingCoefficients coeffs = table48k();
        std::array<std::array<Stage, 2>, 2> state {};   // [channel][stage]
    };
}
