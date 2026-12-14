namespace dspcore
{
    int TruePeak::stagesFor (double sampleRate) noexcept
    {
        return sampleRate < 88200.0 - 1.0 ? 2 : (sampleRate < 176400.0 - 1.0 ? 1 : 0);
    }

    void TruePeak::prepare (double sampleRate, int maxBlock)
    {
        using OS = juce::dsp::Oversampling<float>;
        oversampler = std::make_unique<OS> (2, (size_t) stagesFor (sampleRate), OS::filterHalfBandFIREquiripple);   // juce_Oversampling.h:98
        oversampler->initProcessing ((size_t) juce::jmax (1, maxBlock));                                          // juce_Oversampling.h:132
        reset();
    }

    void TruePeak::reset() noexcept DSPCORE_NONBLOCKING
    {
        if (oversampler != nullptr)
            oversampler->reset();                                                                                  // juce_Oversampling.h:135
    }

    float TruePeak::process (const juce::dsp::AudioBlock<const float>& block) noexcept DSPCORE_NONBLOCKING
    {
        if (oversampler == nullptr || block.getNumSamples() == 0)
            return 0.0f;

        const auto up = oversampler->processSamplesUp (block);                                                      // juce_Oversampling.h:144
        auto peak = 0.0f;

        for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
        {
            const auto* p = up.getChannelPointer (ch);

            for (size_t i = 0; i < up.getNumSamples(); ++i)
                peak = juce::jmax (peak, std::abs (p[i]));
        }

        return peak;
    }
}
