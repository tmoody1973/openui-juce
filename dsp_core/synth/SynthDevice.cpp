namespace dspcore
{
    namespace
    {
        constexpr float synthOscSmoothSeconds = 0.020f;   // spec 3.2 table: detune and level

        constexpr float synthLevelFloorDb = -60.0f;   // the parameter's minimum: "off" (spec 3.2)

        /** The smoother runs on (gain + synthRampOffset), so a level at the floor sits at the offset and a
            ramp to or from "off" is continuous in the output gain (output = smoothed - offset, 0 at the floor). */
        constexpr float synthRampOffset = 0.001f;

        float synthOscGain (const juce::AudioParameterFloat* p) noexcept DSPCORE_NONBLOCKING
        {
            return p->get() <= synthLevelFloorDb ? 0.0f : juce::Decibels::decibelsToGain (p->get());
        }

        BlepOsc::Wave synthWave (const juce::AudioParameterChoice* p) noexcept DSPCORE_NONBLOCKING
        {
            switch (p->getIndex())
            {
                case 1:  return BlepOsc::Wave::square;
                case 2:  return BlepOsc::Wave::sine;
                default: return BlepOsc::Wave::saw;
            }
        }
    }

    SynthDevice::SynthDevice (const SynthRefs& r) : refs (r) {}

    void SynthDevice::prepare (double sampleRate, int)
    {
        for (auto& v : voices)
            v.prepare (sampleRate);

        for (auto& s : detune)
            s.reset (sampleRate, synthOscSmoothSeconds);

        for (auto& s : level)
            s.reset (sampleRate, synthOscSmoothSeconds);

        reset();
    }

    void SynthDevice::reset() noexcept
    {
        for (auto& v : voices)
            v.stop();

        picker.reset();

        for (size_t o = 0; o < 2; ++o)
        {
            detune[o].setCurrentAndTargetValue (refs.osc[o].detune->get());
            levelGain[o] = synthOscGain (refs.osc[o].level);
            level[o].setCurrentAndTargetValue (levelGain[o] + synthRampOffset);
            pushedLevel[o] = oscGain (o);
        }
    }

    /** The osc gain: smoothed (20 ms, multiplicative) while moving, exactly the parameter's gain once it has
        arrived, and exactly 0 at the -60 dB floor, with no step either way. */
    float SynthDevice::oscGain (size_t o) const noexcept DSPCORE_NONBLOCKING
    {
        return level[o].isSmoothing() ? juce::jmax (0.0f, level[o].getCurrentValue() - synthRampOffset) : levelGain[o];
    }

    int SynthDevice::numActive() const noexcept
    {
        return (int) std::count_if (voices.begin(), voices.end(), [] (const SynthVoice& v) { return v.active(); });
    }

    void SynthDevice::setTargets() noexcept DSPCORE_NONBLOCKING
    {
        for (size_t o = 0; o < 2; ++o)
        {
            detune[o].setTargetValue (refs.osc[o].detune->get());
            levelGain[o] = synthOscGain (refs.osc[o].level);
            level[o].setTargetValue (levelGain[o] + synthRampOffset);
        }
    }

    VoiceNote SynthDevice::makeNote (int note) const noexcept DSPCORE_NONBLOCKING
    {
        VoiceNote n;
        n.note = note;

        for (size_t o = 0; o < 2; ++o)
        {
            n.wave[o] = synthWave (refs.osc[o].wave);
            n.octave[o] = refs.osc[o].octave->get();
            n.detuneCents[o] = detune[o].getCurrentValue();
            n.level[o] = oscGain (o);
        }

        n.attackSeconds = (double) refs.attack->get() / 1000.0;     // read at note-on (spec 3.2)
        n.decaySeconds = (double) refs.decay->get() / 1000.0;
        n.sustain = refs.sustain->get();
        return n;
    }

    void SynthDevice::handleMidi (const juce::MidiMessageMetadata& event) noexcept DSPCORE_NONBLOCKING
    {
        if (event.numBytes < 3)
            return;

        const auto status = event.data[0] & 0xF0;
        const auto note = (int) event.data[1];

        if (status == 0x90 && event.data[2] > 0)
        {
            const auto voice = picker.noteOn (note);
            voices[(size_t) voice].startNote (makeNote (note));
        }
        else if (status == 0x80 || status == 0x90)
        {
            const auto voice = picker.noteOff (note);

            if (voice >= 0)
            {
                voices[(size_t) voice].release ((double) refs.release->get() / 1000.0);   // read at note-off

                if (! voices[(size_t) voice].active())
                    picker.voiceFinished (voice);   // a zero-length release stops the voice at once
            }
        }
    }

    void SynthDevice::advanceSmoothers() noexcept DSPCORE_NONBLOCKING
    {
        for (int o = 0; o < 2; ++o)
        {
            if (detune[(size_t) o].isSmoothing())
            {
                const auto cents = detune[(size_t) o].getNextValue();

                for (auto& v : voices)
                    if (v.active())
                        v.setDetune (o, cents);
            }

            if (level[(size_t) o].isSmoothing())
                level[(size_t) o].getNextValue();

            const auto gain = oscGain ((size_t) o);

            if (! juce::approximatelyEqual (gain, pushedLevel[(size_t) o]))
            {
                pushedLevel[(size_t) o] = gain;

                for (auto& v : voices)
                    if (v.active())
                        v.setLevel (o, gain);
            }
        }
    }

    void SynthDevice::renderRange (juce::AudioBuffer<float>& audio, int from, int to) noexcept DSPCORE_NONBLOCKING
    {
        auto* left = audio.getWritePointer (0);
        auto* right = audio.getNumChannels() > 1 ? audio.getWritePointer (1) : nullptr;

        for (int i = from; i < to; ++i)
        {
            advanceSmoothers();
            float sum = 0.0f;

            for (int v = 0; v < numVoices; ++v)
            {
                if (! voices[(size_t) v].active())
                    continue;

                sum += voices[(size_t) v].process();

                if (! voices[(size_t) v].active())
                    picker.voiceFinished (v);
            }

            left[i] = sum;

            if (right != nullptr)
                right[i] = sum;
        }
    }

    void SynthDevice::process (juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi) noexcept DSPCORE_NONBLOCKING
    {
        audio.clear();
        setTargets();

        const auto n = audio.getNumSamples();
        auto pos = 0;

        for (const auto event : midi)
        {
            const auto at = juce::jlimit (pos, n, event.samplePosition);
            renderRange (audio, pos, at);
            handleMidi (event);
            pos = at;
        }

        renderRange (audio, pos, n);
    }
}
