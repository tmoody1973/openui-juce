#pragma once

namespace dspcore
{
    /** Message-thread spectrum (spec 3.6) over the mono (L+R)/2 signal: FFT order 11 (2048 points), Hann window,
        hop 1024. A bin's level is 20 log10(2 |X_k| / sum(w)), so a 0 dBFS sine on a bin centre reads 0 dB (the
        Hann coherent gain, about 0.5, corrected exactly). Reduced to 64 log bands from 20 Hz to 20 kHz, max per
        band; a band holding no bin centre takes the bin nearest its geometric centre.
        Also keeps the most recent 2048 samples: the scope ring of design 6.6. */
    class Spectrum
    {
    public:
        static constexpr int order = 11, size = 1 << order, hop = 1024, numBands = 64;
        static constexpr double lowHz = 20.0, highHz = 20000.0;

        void prepare (double sampleRate);
        void reset() noexcept;

        /** Appends one sample; recomputes the bands when a hop completes. */
        void push (float x) noexcept;

        const std::array<float, numBands>& bands() const noexcept { return bandDb; }

        /** The last n (<= size) samples, oldest first, into dest. */
        void copyRecent (float* dest, int n) const noexcept;

        /** Band b covers bins [first, last] (inclusive); exposed for the tests. */
        std::pair<int, int> binsOfBand (int b) const noexcept { return bandBins[(size_t) b]; }

    private:
        void compute() noexcept;

        std::unique_ptr<juce::dsp::FFT> fft;
        std::unique_ptr<juce::dsp::WindowingFunction<float>> window;
        double windowSum = 1.0;
        std::vector<float> ring, work;
        int ringPos = 0, sinceFft = 0;
        std::array<std::pair<int, int>, numBands> bandBins {};
        std::array<float, numBands> bandDb {};
    };
}
