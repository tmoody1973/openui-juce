namespace dspcore
{
    namespace
    {
        constexpr double masterVolumeSmoothSeconds = 0.020;   // spec 3.5 table: 20 ms mul
    }

    float MasterDevice::targetGain() const noexcept DSPCORE_NONBLOCKING
    {
        return juce::Decibels::decibelsToGain (refs.volume->get(), -1000.0f);
    }

    void MasterDevice::prepare (double sampleRate, int)
    {
        limiter.prepare (sampleRate);
        volume.reset (sampleRate, masterVolumeSmoothSeconds);   // juce_SmoothedValue.h:268
        reset();
    }

    void MasterDevice::reset() noexcept
    {
        limiter.reset();
        limiter.setEnabled (refs.limiter->get(), true);
        volume.setCurrentAndTargetValue (targetGain());          // juce_SmoothedValue.h:87
    }

    void MasterDevice::process (juce::AudioBuffer<float>& audio, const juce::MidiBuffer&) noexcept DSPCORE_NONBLOCKING
    {
        volume.setTargetValue (targetGain());                    // juce_SmoothedValue.h:287
        const auto channels = juce::jmin (2, audio.getNumChannels());
        auto* const* data = audio.getArrayOfWritePointers();

        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            const auto g = volume.getNextValue();                // juce_SmoothedValue.h:312

            for (int ch = 0; ch < channels; ++ch)
                data[ch][i] *= g;
        }

        limiter.setEnabled (refs.limiter->get());
        limiter.process (audio);
    }
}
