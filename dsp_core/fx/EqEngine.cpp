namespace dspcore
{
    namespace
    {
        constexpr double eqShelfQ = 0.707, eqBellQ = 1.0;   // spec 3.3.1
        using EqArray = juce::dsp::IIR::ArrayCoefficients<double>;
    }

    void EqEngine::prepare (const juce::dsp::ProcessSpec& spec)
    {
        fs = spec.sampleRate;

        // Second-order from the start, so Filter::reset sizes its state here and never on the audio thread
        // (a change of order reallocates: juce_IIRFilter_Impl.h:79-84, reached through check(), :238-244).
        for (auto& c : coefficients)
            c = new Coefficients (EqArray::makePeakFilter (fs, 1000.0, 1.0, 1.0));

        for (auto& channel : filters)
            for (size_t b = 0; b < (size_t) numBands; ++b)
            {
                channel[b].coefficients = coefficients[b];
                channel[b].prepare (spec);
            }

        fresh = true;
    }

    void EqEngine::reset() noexcept DSPCORE_NONBLOCKING
    {
        for (auto& channel : filters)
            for (auto& f : channel)
                f.reset();   // order unchanged: only clears the state (juce_IIRFilter_Impl.h:86-87)

        fresh = true;
    }

    /** Assigning a 6-value array reuses the coefficient storage reserved at construction
        (juce_IIRFilter.h:161, juce_IIRFilter_Impl.h:52-53): no allocation. */
    void EqEngine::setParams (const std::array<float, numFxParams>& p, double) noexcept DSPCORE_NONBLOCKING
    {
        if (! fresh && p == last)
            return;

        last = p;
        fresh = false;

        const auto gain = [&p] (size_t i) { return (double) juce::Decibels::decibelsToGain (fxmap::linear (p[i], -18.0f, 18.0f)); };
        const auto lowHz = (double) fxmap::logarithmic (p[1], 20.0f, 500.0f);
        const auto midHz = (double) fxmap::logarithmic (p[3], 200.0f, 8000.0f);
        const auto highHz = juce::jmin ((double) fxmap::logarithmic (p[5], 2000.0f, 18000.0f), 0.45 * fs);

        *coefficients[0] = EqArray::makeLowShelf (fs, lowHz, eqShelfQ, gain (0));
        *coefficients[1] = EqArray::makePeakFilter (fs, midHz, eqBellQ, gain (2));
        *coefficients[2] = EqArray::makeHighShelf (fs, highHz, eqShelfQ, gain (4));
    }

    void EqEngine::process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING
    {
        const auto channels = juce::jmin (block.getNumChannels(), (size_t) maxChannels);

        for (size_t ch = 0; ch < channels; ++ch)
        {
            auto* s = block.getChannelPointer (ch);
            auto& bands = filters[ch];

            for (size_t i = 0; i < block.getNumSamples(); ++i)
            {
                auto x = (double) s[i];

                for (auto& f : bands)
                    x = f.processSample (x);

                s[i] = (float) x;
            }
        }
    }
}
