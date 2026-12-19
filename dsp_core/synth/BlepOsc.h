#pragma once

namespace dspcore
{
    /** A band-limited step (BLEP) table: the integral of a Kaiser-windowed sinc, 16 samples wide (8 either
        side), sampled 256 times per sample. Built once, off the audio thread, by the first oscillator that
        is constructed (the oscillators live in voices, which are constructed with the device). Amendment 4. */
    class BlepTable
    {
    public:
        static constexpr int halfWidth = 8, oversample = 256;
        static constexpr int size = 2 * halfWidth * oversample + 1;

        static const BlepTable& get()
        {
            static const BlepTable table;
            return table;
        }

        /** Band-limited step minus the ideal step, for x samples after the discontinuity (negative = before).
            Zero outside the window. Added (times the jump) to the naive waveform. */
        float residual (double x) const noexcept DSPCORE_NONBLOCKING
        {
            if (x <= -halfWidth || x >= halfWidth)
                return 0.0f;

            const auto pos = (x + halfWidth) * oversample;
            // x just below halfWidth can round pos up to exactly size - 1; interpolate the last interval with
            // frac = 1 there (the same value) so step[i + 1] never reads past the table.
            const auto i = juce::jmin ((int) pos, size - 2);
            const auto frac = (float) (pos - (double) i);
            const auto v = step[(size_t) i] + frac * (step[(size_t) i + 1] - step[(size_t) i]);
            return x >= 0.0 ? v - 1.0f : v;
        }

    private:
        BlepTable()
        {
            // Pass band to 0.43 of the sample rate, Kaiser beta 7: the stop band starts at Nyquist, so the
            // partials above Nyquist (the ones that alias) are rejected, at the cost of the top few kHz.
            constexpr double cutoff = 0.43, beta = 7.0;
            const auto bessel0 = [] (double x)
            {
                double sum = 1.0, term = 1.0;

                for (int k = 1; k < 40; ++k)
                {
                    term *= (x / (2.0 * k)) * (x / (2.0 * k));
                    sum += term;
                }

                return sum;
            };

            std::array<double, (size_t) size> cumulative {};
            const auto h = 1.0 / oversample;
            double previous = 0.0, total = 0.0;

            for (int i = 0; i < size; ++i)
            {
                const auto t = -halfWidth + i * h;
                const auto w = bessel0 (beta * std::sqrt (juce::jmax (0.0, 1.0 - (t / halfWidth) * (t / halfWidth)))) / bessel0 (beta);
                const auto a = juce::MathConstants<double>::pi * 2.0 * cutoff * t;
                const auto g = w * 2.0 * cutoff * (std::abs (a) < 1.0e-12 ? 1.0 : std::sin (a) / a);

                if (i > 0)
                    total += 0.5 * h * (previous + g);

                cumulative[(size_t) i] = total;
                previous = g;
            }

            for (size_t i = 0; i < (size_t) size; ++i)
                step[i] = (float) (cumulative[i] / total);   // 0 at the left edge, exactly 1 at the right
        }

        std::array<float, (size_t) size> step {};
    };

    /** Saw, square and sine oscillator (spec 3.2, amendment 4). Phase is a double. Saw and square are the
        naive waveform plus a band-limited-step residual at each jump (square: two per cycle), looked up
        from the table for every jump within 8 samples of the current one. Sine is std::sin of the phase.
        There is no look-ahead: the jump positions follow from the phase. */
    class BlepOsc
    {
    public:
        enum class Wave { saw, square, sine };

        void setWave (Wave w) noexcept DSPCORE_NONBLOCKING { wave = w; }

        /** The step is capped at Nyquist so the phase can never run away. */
        void setFrequency (double hz, double fs) noexcept DSPCORE_NONBLOCKING { dt = juce::jlimit (1.0e-9, 0.5, hz / fs); }
        void reset (double startPhase = 0.0) noexcept DSPCORE_NONBLOCKING { phase = startPhase; }

        float next() noexcept DSPCORE_NONBLOCKING
        {
            double y = 0.0;

            switch (wave)
            {
                case Wave::sine:   y = std::sin (juce::MathConstants<double>::twoPi * phase); break;
                case Wave::saw:    y = 2.0 * phase - 1.0 - 2.0 * residuals (phase / dt); break;
                case Wave::square:
                {
                    const auto second = phase >= 0.5 ? phase - 0.5 : phase + 0.5;
                    y = (phase < 0.5 ? 1.0 : -1.0) + 2.0 * residuals (phase / dt) - 2.0 * residuals (second / dt);
                    break;
                }
            }

            phase += dt;
            phase -= std::floor (phase);
            return (float) y;
        }

    private:
        /** Sum of the residuals of every jump of one train, `u` samples after the latest one. */
        double residuals (double u) const noexcept DSPCORE_NONBLOCKING
        {
            const auto period = 1.0 / dt;
            auto x = u - period * std::floor ((u + BlepTable::halfWidth) / period);   // the earliest jump in reach
            double sum = 0.0;

            for (; x < BlepTable::halfWidth; x += period)
                sum += (double) table->residual (x);

            return sum;
        }

        const BlepTable* table = &BlepTable::get();
        Wave wave = Wave::saw;
        double phase = 0.0, dt = 0.0;
    };
}
