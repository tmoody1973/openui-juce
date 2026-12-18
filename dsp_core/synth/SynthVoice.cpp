namespace dspcore
{
    void SynthVoice::prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        fadeSteps = juce::jmax (1, (int) std::llround (stealFadeSeconds * fs));
        envelope.prepare (fs);
        stop();
    }

    void SynthVoice::updateFrequency (int o) noexcept DSPCORE_NONBLOCKING
    {
        // spec 3.2: 440 x 2^((note - 69)/12 + octave + detune/1200), plus the modulation input
        const auto exponent = (double) (current.note - 69) / 12.0 + (double) current.octave[(size_t) o]
                              + (double) detune[(size_t) o] / 1200.0 + (double) mod.pitchSemis / 12.0;
        osc[(size_t) o].setFrequency (440.0 * std::exp2 (exponent), fs);
    }

    void SynthVoice::begin (const VoiceNote& n) noexcept DSPCORE_NONBLOCKING
    {
        stop();
        current = n;

        for (int o = 0; o < kRunningOsc; ++o)
        {
            detune[(size_t) o] = n.detuneCents[(size_t) o];
            level[(size_t) o] = n.level[(size_t) o];
            osc[(size_t) o].setWave (n.wave[(size_t) o]);
            osc[(size_t) o].reset();
            updateFrequency (o);
        }

        envelope.noteOn (n.attackSeconds, n.decaySeconds, n.sustain);
        isActive = true;
    }

    void SynthVoice::startNote (const VoiceNote& n) noexcept DSPCORE_NONBLOCKING
    {
        if (! isActive)
        {
            begin (n);
            return;
        }

        if (! isFading)
        {
            isFading = true;
            fadeCounter = 0;
        }

        pending = n;      // a second steal during the fade replaces the note waiting to start
        hasPending = true;
    }

    void SynthVoice::release (double seconds) noexcept DSPCORE_NONBLOCKING
    {
        if (hasPending)
        {
            hasPending = false;   // released before it began: it was shorter than the 3 ms fade
            return;
        }

        if (! isActive || isFading)
            return;

        envelope.noteOff (seconds);

        if (! envelope.active())
            stop();
    }

    void SynthVoice::stop() noexcept DSPCORE_NONBLOCKING
    {
        envelope.reset();
        isActive = isFading = hasPending = false;
        fadeCounter = 0;
        lastEnv = 0.0f;
    }

    void SynthVoice::setDetune (int o, float cents) noexcept DSPCORE_NONBLOCKING
    {
        detune[(size_t) o] = cents;
        updateFrequency (o);
    }

    void SynthVoice::setMod (const VoiceMod& m) noexcept DSPCORE_NONBLOCKING
    {
        const auto pitchChanged = ! juce::approximatelyEqual (m.pitchSemis, mod.pitchSemis);
        mod = m;

        if (pitchChanged)
            for (int o = 0; o < kRunningOsc; ++o)
                updateFrequency (o);
    }

    float SynthVoice::process() noexcept DSPCORE_NONBLOCKING
    {
        if (! isActive)
            return 0.0f;

        float sum = 0.0f;

        for (int o = 0; o < kRunningOsc; ++o)
            sum += osc[(size_t) o].next() * level[(size_t) o];

        const auto env = envelope.next();
        lastEnv = env;
        auto out = filterSlot.process (sum * 0.25f) * env * mod.level;

        if (isFading)
        {
            ++fadeCounter;   // linear 1 -> 0 over exactly fadeSteps samples, from an integer count
            out *= juce::jmax (0.0f, 1.0f - (float) ((double) fadeCounter / (double) fadeSteps));

            if (fadeCounter >= fadeSteps)
            {
                auto next = pending;
                next.detuneCents = detune;   // the smoothed values now, not those captured at note-on
                next.level = level;
                const auto start = hasPending;
                stop();

                if (start)
                    begin (next);
            }
        }
        else if (! envelope.active())
        {
            stop();   // release finished (the last sample is still returned)
        }

        return out;
    }
}
