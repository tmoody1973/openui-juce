namespace dspcore
{
    namespace
    {
        constexpr double tapBlockSeconds = 0.010;   // Amendment 10: sub-block power and true peak every 10 ms
        constexpr double tapMonoSeconds = 0.5;      // mono FIFO capacity between reads
    }

    void AnalysisTap::prepare (double sampleRate, int maxBlock)
    {
        fs = sampleRate;
        blockLength = juce::jmax (1, (int) std::lround (tapBlockSeconds * sampleRate));
        rms.prepare (sampleRate);
        kWeighting.prepare (KWeighting::coefficientsFor (sampleRate));
        truePeak.prepare (sampleRate, maxBlock);
        records.resize (recordCapacity);
        mono.resize ((int) std::lround (tapMonoSeconds * sampleRate));
        loudness.prepare();
        spectrum.prepare (sampleRate);

        blockSquares = {};
        blockTruePeak = 0.0f;
        blockFill = 0;

        for (auto& p : pendingPeak) p.store (0.0f);
        for (auto& r : rmsMeanSquare) r.store (0.0f);
        for (auto& b : ballistics) b.reset();

        samplesPushed.store (0);
        samplesAtLastRead = 0;
    }

    void AnalysisTap::raiseTo (std::atomic<float>& target, float value) noexcept DSPCORE_NONBLOCKING
    {
        auto current = target.load (std::memory_order_relaxed);

        while (value > current && ! target.compare_exchange_weak (current, value, std::memory_order_relaxed))
        {
        }
    }

    void AnalysisTap::finishBlock() noexcept DSPCORE_NONBLOCKING
    {
        const auto record = BlockRecord { (blockSquares[0] + blockSquares[1]) / blockLength, blockTruePeak, audioEpoch };
        records.write (1, [&] (int) { return record; });
        blockSquares = {};
        blockTruePeak = 0.0f;
        blockFill = 0;
    }

    /** `count` samples that do not cross a 10 ms sub-block boundary. */
    void AnalysisTap::pushSegment (const juce::AudioBuffer<float>& audio, int offset, int count, int channels) noexcept DSPCORE_NONBLOCKING
    {
        for (int ch = 0; ch < channels; ++ch)
        {
            const auto* x = audio.getReadPointer (ch, offset);
            auto peak = 0.0f;
            auto squares = 0.0;

            for (int i = 0; i < count; ++i)
            {
                peak = juce::jmax (peak, std::abs (x[i]));
                rms.push (ch, x[i]);
                const auto k = kWeighting.process (ch, (double) x[i]);
                squares += k * k;
            }

            raiseTo (pendingPeak[(size_t) ch], peak);
            blockSquares[(size_t) ch] += squares;
        }

        const auto block = juce::dsp::AudioBlock<const float> (audio).getSubsetChannelBlock (0, (size_t) channels)   // juce_AudioBlock.h:177
                                                                     .getSubBlock ((size_t) offset, (size_t) count);  // juce_AudioBlock.h:383
        blockTruePeak = juce::jmax (blockTruePeak, truePeak.process (block));
        blockFill += count;

        if (blockFill == blockLength)
            finishBlock();
    }

    void AnalysisTap::pushMono (const juce::AudioBuffer<float>& audio, int channels) noexcept DSPCORE_NONBLOCKING
    {
        const auto* l = audio.getReadPointer (0);
        const auto* r = audio.getReadPointer (channels - 1);
        mono.write (audio.getNumSamples(), [&] (int i) { return 0.5f * (l[i] + r[i]); });
    }

    void AnalysisTap::push (const juce::AudioBuffer<float>& audio) noexcept DSPCORE_NONBLOCKING
    {
        followReset();
        const auto channels = juce::jmin (2, audio.getNumChannels());
        const auto total = audio.getNumSamples();

        if (channels == 0 || total == 0)
            return;

        for (int offset = 0; offset < total;)
        {
            const auto count = juce::jmin (total - offset, blockLength - blockFill);
            pushSegment (audio, offset, count, channels);
            offset += count;
        }

        for (int ch = 0; ch < 2; ++ch)
            rmsMeanSquare[(size_t) ch].store ((float) rms.meanSquare (juce::jmin (ch, channels - 1)), std::memory_order_relaxed);

        pushMono (audio, channels);
        samplesPushed.fetch_add (total, std::memory_order_release);
    }

    void AnalysisTap::resetCapture()
    {
        resetEpoch.fetch_add (1, std::memory_order_release);
        loudness.resetCapture();
    }

    /** Audio side, start of push(): after a resetCapture() the half-built 10 ms sub-block and the filter states hold
        audio from before it; drop them. Records from earlier pushes are dropped by read() (their epoch is old). */
    void AnalysisTap::followReset() noexcept DSPCORE_NONBLOCKING
    {
        const auto epoch = resetEpoch.load (std::memory_order_acquire);

        if (epoch == audioEpoch)
            return;

        audioEpoch = epoch;
        blockSquares = {};
        blockTruePeak = 0.0f;
        blockFill = 0;
        kWeighting.reset();
        truePeak.reset();   // clears the oversampler's buffers and filters, no allocation (juce_Oversampling.cpp:696-705)
    }

    AnalysisReadout AnalysisTap::read()
    {
        const auto now = samplesPushed.load (std::memory_order_acquire);
        const auto elapsed = (double) (now - samplesAtLastRead) / fs;
        samplesAtLastRead = now;

        const auto epoch = resetEpoch.load (std::memory_order_acquire);
        records.drain ([this, epoch] (const BlockRecord& r)
        {
            if (r.epoch == epoch)   // older records hold audio from before a resetCapture()
                loudness.addSubBlock (r.power, r.truePeak);
        });
        mono.drain ([this] (float x) { spectrum.push (x); });

        AnalysisReadout out;

        for (size_t ch = 0; ch < 2; ++ch)
        {
            out.peakDb[ch] = ballistics[ch].update (pendingPeak[ch].exchange (0.0f), elapsed);
            out.rmsDb[ch] = meterPowerToDb ((double) rmsMeanSquare[ch].load (std::memory_order_relaxed));
        }

        out.momentary = loudness.momentary();
        out.shortTerm = loudness.shortTerm();
        out.integrated = loudness.integrated();
        out.truePeakDb = loudness.blockTruePeakDb();   // spec 3.6 $true_peak: max per 100 ms block
        out.spectrum = spectrum.bands();
        return out;
    }
}
