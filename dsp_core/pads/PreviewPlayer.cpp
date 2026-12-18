namespace dspcore
{
    void PreviewPlayer::prepare (double sampleRate, int)
    {
        fs = sampleRate;
        fadeSamples = juce::jmax (1, juce::roundToInt (fadeSeconds * sampleRate));
        seen = store.currentPreview();   // adopt what is there: a re-prepare does not replay it
        store.setReader (seenReader, seen);
        wantStart = false;
        goIdle();
    }

    void PreviewPlayer::reset() noexcept
    {
        goIdle();
    }

    void PreviewPlayer::goIdle() noexcept DSPCORE_NONBLOCKING
    {
        reader.stop();
        store.setReader (playReader, nullptr);
        state = State::idle;
        ramp = 0;
        isBusy.store (false);
    }

    /** READER CONTRACT: the buffer is named in the same block it was read from the slot (process() did that). */
    void PreviewPlayer::startSeen() noexcept DSPCORE_NONBLOCKING
    {
        wantStart = false;
        reader.start (seen, 0.0, seen->fileRate / fs);
        store.setReader (playReader, seen);
        state = State::fadingIn;
        ramp = 0;
        isBusy.store (true);
    }

    void PreviewPlayer::process (juce::AudioBuffer<float>& audio, const juce::MidiBuffer&) noexcept DSPCORE_NONBLOCKING
    {
        const auto count = audio.getNumSamples();
        auto* left = audio.getWritePointer (0);
        auto* right = audio.getWritePointer (1);

        if (const auto* now = store.currentPreview(); now != seen)
        {
            store.setReader (seenReader, now);   // named before anything else touches it
            seen = now;
            wantStart = now != nullptr;

            if (state == State::fadingIn || state == State::playing)
                state = State::fadingOut;        // a new sample, or an emptied slot: fade out from where the gain is
        }

        for (int i = 0; i < count; ++i)
        {
            if (state == State::idle && wantStart)
                startSeen();

            if (state == State::idle)
            {
                left[i] = right[i] = 0.0f;
                continue;
            }

            if (state == State::fadingOut)
                ramp = juce::jmax (0, ramp - 1);

            // The last fadeSamples frames of the file fade out too (Amendment 15 clarification): (remaining - 1) so the
            // final frame is exactly 0. Both ramps are 1 elsewhere; the smaller one wins (a stop during the tail).
            const auto endGain = raisedCosine ((float) ((reader.remaining() - 1.0) / (double) fadeSamples));
            const auto gain = juce::jmin (raisedCosine ((float) ((double) ramp / (double) fadeSamples)), endGain);
            const auto frame = reader.next();
            left[i] = frame.l * gain;
            right[i] = frame.r * gain;

            if (state == State::fadingIn && ++ramp >= fadeSamples)
                state = State::playing;

            if (reader.finished() || (state == State::fadingOut && ramp == 0))
                goIdle();
        }
    }
}
