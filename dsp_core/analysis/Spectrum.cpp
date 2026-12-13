namespace dspcore
{
    namespace
    {
        constexpr float spectrumFloorDb = -200.0f;

        /** Bins with centres in [lo, hi); if none, the bin nearest the band's geometric centre. */
        std::pair<int, int> spectrumBandBins (double lo, double hi, double binHz, int lastBin)
        {
            const auto first = (int) std::ceil (lo / binHz);
            const auto last = juce::jmin (lastBin, (int) std::ceil (hi / binHz) - 1);

            if (first <= last)
                return { first, last };

            const auto nearest = juce::jlimit (0, lastBin, (int) std::lround (std::sqrt (lo * hi) / binHz));
            return { nearest, nearest };
        }
    }

    void Spectrum::prepare (double sampleRate)
    {
        fft = std::make_unique<juce::dsp::FFT> (order);                                                // juce_FFT.h:58
        window = std::make_unique<juce::dsp::WindowingFunction<float>> ((size_t) size,
                                                                         juce::dsp::WindowingFunction<float>::hann, false);   // juce_Windowing.h:73
        std::vector<float> ones ((size_t) size, 1.0f);
        window->multiplyWithWindowingTable (ones.data(), (size_t) size);                                // juce_Windowing.h:104
        windowSum = std::accumulate (ones.begin(), ones.end(), 0.0);

        ring.assign ((size_t) size, 0.0f);
        work.assign ((size_t) size * 2, 0.0f);   // performFrequencyOnlyForwardTransform needs 2 x size (juce_FFT.h:107-115)

        const auto binHz = sampleRate / size;
        const auto ratio = std::pow (highHz / lowHz, 1.0 / numBands);

        for (int b = 0; b < numBands; ++b)
            bandBins[(size_t) b] = spectrumBandBins (lowHz * std::pow (ratio, b), lowHz * std::pow (ratio, b + 1), binHz, size / 2);

        reset();
    }

    void Spectrum::reset() noexcept
    {
        std::fill (ring.begin(), ring.end(), 0.0f);
        ringPos = sinceFft = 0;
        bandDb.fill (spectrumFloorDb);
    }

    void Spectrum::push (float x) noexcept
    {
        ring[(size_t) ringPos] = x;
        ringPos = (ringPos + 1) % size;

        if (++sinceFft == hop)
        {
            sinceFft = 0;
            compute();
        }
    }

    void Spectrum::copyRecent (float* dest, int n) const noexcept
    {
        n = juce::jlimit (0, size, n);

        for (int i = 0; i < n; ++i)
            dest[i] = ring[(size_t) ((ringPos - n + i + size) % size)];
    }

    void Spectrum::compute() noexcept
    {
        copyRecent (work.data(), size);
        std::fill (work.begin() + size, work.end(), 0.0f);
        window->multiplyWithWindowingTable (work.data(), (size_t) size);
        fft->performFrequencyOnlyForwardTransform (work.data(), true);                                  // juce_FFT.h:114

        for (int b = 0; b < numBands; ++b)
        {
            const auto [first, last] = bandBins[(size_t) b];
            const auto peak = *std::max_element (work.begin() + first, work.begin() + last + 1);
            bandDb[(size_t) b] = (float) meterGainToDb (2.0 * (double) peak / windowSum);
        }
    }
}
