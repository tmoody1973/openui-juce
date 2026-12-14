namespace dspcore
{
    namespace
    {
        constexpr double loudAbsoluteGate = -70.0, loudRelativeGate = -10.0;   // BS.1770-5 eq. 5 and the text after it
        constexpr int loudPeakSpacing = 30, loudMaxPeaks = 5;                  // 3 s apart in 100 ms values; five peaks
        constexpr double loudSecondsPerBlock = 0.1;
        const double loudSilence = -std::numeric_limits<double>::infinity();

        /** Mean of the powers whose loudness is strictly above `gate` (BS.1770-5: J_g = {j : l_j > Gamma}).
            Compared as powers (l_j > Gamma <=> z_j > 10^((Gamma + 0.691) / 10)): one pow per call, not a log per block. */
        double loudMeanAbove (std::span<const double> powers, double gate, int& kept)
        {
            const auto threshold = std::pow (10.0, (gate + 0.691) / 10.0);
            double sum = 0.0;
            kept = 0;

            for (auto p : powers)
                if (p > threshold)
                {
                    sum += p;
                    ++kept;
                }

            return kept > 0 ? sum / kept : 0.0;
        }
    }

    double LoudnessMeter::lufs (double power) noexcept
    {
        return power > 0.0 ? -0.691 + 10.0 * std::log10 (power) : loudSilence;
    }

    double LoudnessMeter::gatedLoudness (std::span<const double> blockPowers)
    {
        int kept = 0;
        const auto absoluteGated = loudMeanAbove (blockPowers, loudAbsoluteGate, kept);

        if (kept == 0)
            return loudSilence;

        const auto relativeGate = lufs (absoluteGated) + loudRelativeGate;
        return lufs (loudMeanAbove (blockPowers, juce::jmax (loudAbsoluteGate, relativeGate), kept));
    }

    double LoudnessMeter::peakDb (float peak) noexcept
    {
        return peak > 0.0f ? 20.0 * std::log10 ((double) peak) : loudSilence;
    }

    void LoudnessMeter::prepare()
    {
        history.assign ((size_t) historyLength, loudSilence);
        gating.reserve ((size_t) historyLength);
        resetCapture();
    }

    void LoudnessMeter::resetCapture()
    {
        recent.fill (0.0);   // blocks before the reset count as silence, so M and S restart with the capture
        recentPos = 0;
        recentSub.fill (0.0);
        subPos = subFill = 0;
        subBlocksSinceReset = 0;
        subSum = 0.0;
        subPeak = 0.0f;
        blocksSinceReset = 0;
        gating.clear();
        integratedLufs = maxMomentaryLufs = maxShortTermLufs = loudSilence;
        maxTruePeak = 0.0f;
        lastTruePeak = 0.0f;   // $true_peak restarts with the capture too (ruling 2f)
    }

    double LoudnessMeter::windowMean (int blocks) const noexcept
    {
        double sum = 0.0;

        for (int i = 1; i <= blocks; ++i)
            sum += recent[(size_t) ((recentPos - i + (int) recent.size()) % (int) recent.size())];

        return sum / blocks;
    }


    double LoudnessMeter::momentary() const noexcept
    {
        double sum = 0.0;

        for (auto p : recentSub)
            sum += p;

        return lufs (sum / momentarySubBlocks);
    }

    /** Amendment 10: M moves every 10 ms; every 10th sub-block closes a 100 ms block for S and the gating. */
    void LoudnessMeter::addSubBlock (double channelSumPower, float truePeak)
    {
        recentSub[(size_t) subPos] = channelSumPower;
        subPos = (subPos + 1) % momentarySubBlocks;

        if (++subBlocksSinceReset >= momentarySubBlocks)   // a whole 400 ms since the reset
            maxMomentaryLufs = juce::jmax (maxMomentaryLufs, momentary());

        subSum += channelSumPower;
        subPeak = juce::jmax (subPeak, truePeak);

        if (++subFill < subBlocksPerBlock)
            return;

        addBlock (subSum / subBlocksPerBlock, subPeak);
        subSum = 0.0;
        subPeak = 0.0f;
        subFill = 0;
    }

    void LoudnessMeter::addBlock (double channelSumPower, float truePeak)
    {
        recent[(size_t) recentPos] = channelSumPower;
        recentPos = (recentPos + 1) % (int) recent.size();
        lastTruePeak = truePeak;
        maxTruePeak = juce::jmax (maxTruePeak, truePeak);

        const auto shortTermNow = shortTerm();
        history[(size_t) (blocksSinceReset % historyLength)] = shortTermNow;
        ++blocksSinceReset;
        maxShortTermLufs = juce::jmax (maxShortTermLufs, shortTermNow);

        if (blocksSinceReset < 4)   // the first gating block needs 4 sub-blocks since the reset
            return;

        gating.push_back (windowMean (4));
        integratedLufs = gatedLoudness (gating);   // ponytail: O(blocks) per 100 ms; a histogram if hours matter
    }

    std::vector<LoudnessPeak> LoudnessMeter::loudestMoments (std::span<const double> values, int64_t firstIndex)
    {
        std::vector<int> order ((size_t) values.size());
        std::iota (order.begin(), order.end(), 0);
        std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return values[(size_t) a] > values[(size_t) b]; });

        std::vector<LoudnessPeak> peaks;
        std::vector<int> taken;

        for (auto i : order)
        {
            if ((int) peaks.size() == loudMaxPeaks || ! std::isfinite (values[(size_t) i]))
                break;

            if (std::all_of (taken.begin(), taken.end(), [i] (int t) { return std::abs (t - i) >= loudPeakSpacing; }))
            {
                taken.push_back (i);
                peaks.push_back ({ (double) (firstIndex + i + 1) * loudSecondsPerBlock, values[(size_t) i] });
            }
        }

        return peaks;
    }

    LoudnessReport LoudnessMeter::makeReport (Standard standard, double integrated, double maxTruePeakDb, double maxMomentary,
                                              double maxShortTerm, std::vector<LoudnessPeak> loudest)
    {
        LoudnessReport r { standard, integrated, maxTruePeakDb, maxMomentary, maxShortTerm, std::move (loudest) };
        const auto ebu = standard == Standard::ebuR128;
        r.target = ebu ? -23.0 : -24.0;          // spec 3.6: EBU R128 -23.0 +-0.5 LU, TP <= -1.0 dBTP
        r.tolerance = ebu ? 0.5 : 2.0;           //           ATSC A/85 -24 +-2 dB, TP <= -2.0 dBTP
        r.truePeakLimit = ebu ? -1.0 : -2.0;

        if (! std::isfinite (integrated))
            return r;   // silence: no gain to suggest, not a pass

        r.suggestedGainDb = r.target - integrated;

        if (std::isfinite (maxTruePeakDb) && maxTruePeakDb + r.suggestedGainDb > r.truePeakLimit)
            r.suggestedGainDb = r.truePeakLimit - maxTruePeakDb;

        r.pass = std::abs (integrated - r.target) <= r.tolerance && maxTruePeakDb <= r.truePeakLimit;
        return r;
    }

    LoudnessReport LoudnessMeter::capture (Standard standard) const
    {
        const auto available = (int) juce::jmin ((int64_t) historyLength, blocksSinceReset);
        const auto first = blocksSinceReset - available;
        std::vector<double> chronological ((size_t) available);

        for (int i = 0; i < available; ++i)
            chronological[(size_t) i] = history[(size_t) ((first + i) % historyLength)];

        return makeReport (standard, integratedLufs, maxTruePeakDb(), maxMomentaryLufs, maxShortTermLufs,
                           loudestMoments (chronological, first));
    }
}
