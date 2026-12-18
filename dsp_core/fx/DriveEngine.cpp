namespace dspcore
{
    namespace
    {
        constexpr float driveToneOffHz = 20000.0f;   // spec 3.3.7: p2 at 20 kHz = tone filter off
    }

    void DriveEngine::prepare (const juce::dsp::ProcessSpec& spec)
    {
        fs = spec.sampleRate;
        // Factor 3 = 2^3 = 8x in three stages (spec amendment 7; juce_Oversampling.h:88, juce_Oversampling.cpp:549-575).
        // The constructor and initProcessing allocate (juce_Oversampling.cpp:572 adds stages, :676-693): message thread only.
        oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
            (size_t) spec.numChannels, (size_t) 3, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
        oversampling->initProcessing ((size_t) spec.maximumBlockSize);
        rawLatency = oversampling->getLatencyInSamples();   // fixed by the filter design, read once (spec 3.3.7)
        latency = (int) std::lround (rawLatency);
        tone.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        tone.prepare (spec);
        toneHz = -1.0f;
    }

    void DriveEngine::reset() noexcept DSPCORE_NONBLOCKING
    {
        if (oversampling == nullptr)   // not prepared yet: nothing to clear
            return;

        oversampling->reset();   // clears the stage buffers and the Thiran delay (juce_Oversampling.cpp:696-705)
        tone.reset();            // fills, no allocation (juce_StateVariableTPTFilter.cpp:86)
    }

    /** Switching the tone filter back on resumes it with the state it held when it was switched off, not a
        cleared one; the step this can make is allowed (C1 exempts Drive; E13 and E14 cover it). */
    void DriveEngine::setTone (float hz) noexcept DSPCORE_NONBLOCKING
    {
        toneOn = hz < driveToneOffHz;

        if (toneOn && ! juce::exactlyEqual (hz, toneHz))
        {
            tone.setCutoffFrequency (juce::jmin (hz, (float) (0.49 * fs)));   // below fs/2 (juce_StateVariableTPTFilter.cpp:54)
            toneHz = hz;
        }
    }

    void DriveEngine::setParams (const std::array<float, numFxParams>& p, double) noexcept DSPCORE_NONBLOCKING
    {
        drive = juce::Decibels::decibelsToGain (fxmap::linear (p[0], 0.0f, 36.0f));   // juce_Decibels.h:54
        setTone (fxmap::logarithmic (p[1], 1000.0f, driveToneOffHz));
        trim = juce::Decibels::decibelsToGain (fxmap::linear (p[2], -24.0f, 6.0f));   // p4-p6 unused
    }

    /** Up 8x (juce_Oversampling.h:144), tanh(g x) x trim on every oversampled sample, down (h:151), then tone.
        The up block is the oversampler's own buffer, so the shaping runs in place with no copy. */
    void DriveEngine::process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING
    {
        auto up = oversampling->processSamplesUp (block);
        const auto channels = juce::jmin (up.getNumChannels(), block.getNumChannels());

        for (size_t ch = 0; ch < channels; ++ch)
        {
            auto* s = up.getChannelPointer (ch);

            for (size_t i = 0; i < up.getNumSamples(); ++i)
                s[i] = std::tanh (drive * s[i]) * trim;
        }

        oversampling->processSamplesDown (block);

        if (toneOn)
            tone.process (juce::dsp::ProcessContextReplacing<float> (block));   // juce_StateVariableTPTFilter.h:123
    }
}
