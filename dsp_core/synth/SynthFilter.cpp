namespace dspcore
{
    namespace
    {
        constexpr float filterSmoothSeconds = 0.020f;   // spec 3.2 table: cutoff, resonance, level
    }

    SynthFilter::SynthFilter (const SynthRefs& r) : refs (r) {}

    void SynthFilter::prepare (double sampleRate, int maxBlock)
    {
        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) juce::jmax (1, maxBlock), 2 };
        ladder.prepare (spec);
        ladder.setDrive (1.0f);
        ladder.setEnabled (true);

        cutoff.reset (sampleRate, filterSmoothSeconds);
        level.reset (sampleRate, filterSmoothSeconds);
        resonance.reset (sampleRate, filterSmoothSeconds);
        dipLength = juce::jmax (1, (int) std::llround (dipSeconds * sampleRate));
        reset();
    }

    SynthFilter::Mode SynthFilter::wantedMode() const noexcept DSPCORE_NONBLOCKING
    {
        switch (refs.filter->getIndex())
        {
            case 1:  return Mode::BPF24;
            case 2:  return Mode::HPF24;
            default: return Mode::LPF24;
        }
    }

    void SynthFilter::reset() noexcept
    {
        currentMode = wantedMode();
        ladder.setMode (currentMode);
        dipPos = 0;

        cutoff.setCurrentAndTargetValue (refs.cutoff->get());
        resonance.setCurrentAndTargetValue (refs.resonance->get());
        level.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (refs.level->get()));
        ladder.setCutoffFrequencyHz (cutoff.getTargetValue());
        ladder.setResonance (resonance.getTargetValue());
        ladder.reset();
    }

    void SynthFilter::processSub (juce::AudioBuffer<float>& audio, int from, int count) noexcept DSPCORE_NONBLOCKING
    {
        ladder.setCutoffFrequencyHz (cutoff.skip (count));
        ladder.setResonance (resonance.skip (count));

        juce::dsp::AudioBlock<float> whole (audio);
        auto part = whole.getSubBlock ((size_t) from, (size_t) count);
        ladder.process (juce::dsp::ProcessContextReplacing<float> (part));

        const auto want = wantedMode();

        for (int i = from; i < from + count; ++i)
        {
            if (currentMode != want)
                dipPos = juce::jmin (dipLength, dipPos + 1);     // fading out
            else if (dipPos > 0)
                --dipPos;                                        // fading in

            const auto gain = level.getNextValue() * (1.0f - raisedCosine ((float) ((double) dipPos / (double) dipLength)));

            for (int c = 0; c < audio.getNumChannels(); ++c)
                audio.getWritePointer (c)[i] *= gain;
        }

        if (currentMode != want && dipPos >= dipLength)   // silent: the ladder's state is reset by the switch
        {
            ladder.setMode (want);
            currentMode = want;
        }
    }

    void SynthFilter::process (juce::AudioBuffer<float>& audio, const juce::MidiBuffer&) noexcept DSPCORE_NONBLOCKING
    {
        cutoff.setTargetValue (refs.cutoff->get());
        resonance.setTargetValue (refs.resonance->get());
        level.setTargetValue (juce::Decibels::decibelsToGain (refs.level->get()));

        const auto n = audio.getNumSamples();

        for (int pos = 0; pos < n;)
        {
            auto len = juce::jmin (subBlock, n - pos);

            if (currentMode != wantedMode())
                len = juce::jmin (len, juce::jmax (1, dipLength - dipPos));   // end the block where the output is silent

            processSub (audio, pos, len);
            pos += len;
        }
    }
}
