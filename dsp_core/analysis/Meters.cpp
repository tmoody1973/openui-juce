namespace dspcore
{
    void RmsWindow::prepare (double sampleRate)
    {
        for (auto& s : squares)
            s.assign ((size_t) juce::jmax (1L, std::lround (windowSeconds * sampleRate)), 0.0f);

        reset();
    }

    void RmsWindow::reset() noexcept
    {
        for (auto& s : squares)
            std::fill (s.begin(), s.end(), 0.0f);

        sums = {};
        positions = {};
    }

    void RmsWindow::push (int channel, float x) noexcept DSPCORE_NONBLOCKING
    {
        auto& ring = squares[(size_t) channel];
        auto& pos = positions[(size_t) channel];
        auto& sum = sums[(size_t) channel];
        const auto sq = x * x;

        sum += (double) sq - (double) ring[(size_t) pos];
        ring[(size_t) pos] = sq;

        if (++pos == (int) ring.size())
        {
            pos = 0;
            sum = 0.0;

            for (auto v : ring)
                sum += (double) v;
        }
    }

    double RmsWindow::meanSquare (int channel) const noexcept DSPCORE_NONBLOCKING
    {
        const auto& ring = squares[(size_t) channel];
        return ring.empty() ? 0.0 : juce::jmax (0.0, sums[(size_t) channel]) / (double) ring.size();
    }

    double PeakBallistics::update (float blockPeak, double elapsedSeconds) noexcept
    {
        const auto released = juce::jmax (floorDb, displayDb - releaseDbPerSecond * juce::jmax (0.0, elapsedSeconds));
        displayDb = juce::jmax (released, meterGainToDb ((double) blockPeak));
        return displayDb;
    }
}
