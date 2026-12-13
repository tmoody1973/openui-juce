namespace dspcore
{
    namespace
    {
        // Analog prototype constants as libebur128 states them (ebur128/ebur128.c:532-534, :538, :555-556 at
        // commit 1f3fc73c9526c462405613e4fedca5d0f9fad9fc); spec 3.6 quotes them rounded (1681.974 Hz,
        // +3.99984 dB, Q 0.70718; 38.1355 Hz, Q 0.50033). A3 checks they reproduce the BS.1770 table.
        constexpr double kwShelfF0 = 1681.974450955533, kwShelfGainDb = 3.999843853973347, kwShelfQ = 0.7071752369554196;
        constexpr double kwShelfVbExponent = 0.4996667741545416;
        constexpr double kwHighPassF0 = 38.13547087602444, kwHighPassQ = 0.5003270373238773;
    }

    KWeightingCoefficients KWeighting::table48k() noexcept
    {
        // Rec. ITU-R BS.1770-5 (11/2023), Annex 1: Table 1 (p. 4) and Table 2 (p. 5), at 48 kHz.
        return { { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 },
                 { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 } };
    }

    KWeightingCoefficients KWeighting::derive (double sampleRate) noexcept
    {
        auto k = std::tan (juce::MathConstants<double>::pi * kwShelfF0 / sampleRate);
        const auto vh = std::pow (10.0, kwShelfGainDb / 20.0);
        const auto vb = std::pow (vh, kwShelfVbExponent);
        auto a0 = 1.0 + k / kwShelfQ + k * k;

        KWeightingCoefficients c;
        c.shelf = { (vh + vb * k / kwShelfQ + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / kwShelfQ + k * k) / a0,
                    2.0 * (k * k - 1.0) / a0, (1.0 - k / kwShelfQ + k * k) / a0 };

        k = std::tan (juce::MathConstants<double>::pi * kwHighPassF0 / sampleRate);
        a0 = 1.0 + k / kwHighPassQ + k * k;
        c.highPass = { 1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / kwHighPassQ + k * k) / a0 };
        return c;
    }

    KWeightingCoefficients KWeighting::coefficientsFor (double sampleRate) noexcept
    {
        return juce::exactlyEqual (sampleRate, 48000.0) ? table48k() : derive (sampleRate);
    }

    double KWeighting::runStage (const KBiquadCoefficients& c, Stage& s, double x) noexcept DSPCORE_NONBLOCKING
    {
        const auto y = c.b0 * x + s.s1;
        s.s1 = c.b1 * x - c.a1 * y + s.s2;
        s.s2 = c.b2 * x - c.a2 * y;
        return y;
    }

    double KWeighting::process (int channel, double x) noexcept DSPCORE_NONBLOCKING
    {
        auto& st = state[(size_t) channel];
        return runStage (coeffs.highPass, st[1], runStage (coeffs.shelf, st[0], x));
    }
}
