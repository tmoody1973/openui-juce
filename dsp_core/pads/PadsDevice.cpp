namespace dspcore
{
    namespace
    {
        constexpr float padsSmoothSeconds = 0.020f;   // spec 3.1 table: level, pan, pitch, cutoff, resonance
        constexpr float padsMuteSeconds = 0.005f;     // spec 3.1 table: mute; raised cosine (spec Amendment 11)
        constexpr float padsLofiSeconds = 0.010f;     // spec 5 step 3
        constexpr int padsFirstNote = 36;             // spec 2.2: notes 36-51 are pads 1-16
        constexpr float padsDecayMaxMs = 10000.0f;    // spec 3.1: decay at its maximum plays the whole sample
        // Reader slots 0-31 are the play voices (pad x 2 + slot), 32-47 the fade voices. Race invariant: the fade
        // slots must sit ABOVE the play slots. SampleStore::collectGarbage (message thread) scans the slots in
        // ascending order (SampleStore.cpp:198-201) while the audio thread may move a sounding voice in a steal
        // (acquirePlayingSlot): play slot (low) -> fade slot (high), posting the new slot before clearing the old
        // (PadVoice::setReaderIndex). A scan that reads the low slot after it was cleared reads the high one later,
        // so it still sees the buffer and never frees it while it plays. The only move the other way (fade -> play)
        // is of a voice stop() has just emptied, which names no buffer.
        constexpr int padsFadeReaderBase = SampleStore::kMaxReaders / 2;

        constexpr int padsPlayReader (int pad, int slot) noexcept { return pad * PadChannel::numPlaying + slot; }
        constexpr int padsFadeReader (int pad) noexcept { return padsFadeReaderBase + pad; }

        float padsGain (float db) noexcept DSPCORE_NONBLOCKING { return juce::Decibels::decibelsToGain (db); }

        /** Spec 3.1: Q = 0.7071 x 14.142^r, 0.707 .. 10. */
        float padsQ (float resonance) noexcept DSPCORE_NONBLOCKING { return 0.7071f * std::pow (14.142f, resonance); }

        /** Spec 3.1 velocity law: gain in dB = -36 x (1 - v/127). */
        float padsVelocityGain (int velocity) noexcept DSPCORE_NONBLOCKING
        {
            return padsGain (-36.0f * (1.0f - (float) juce::jlimit (1, 127, velocity) / 127.0f));
        }

        /** Constant-power law (spec 3.1, squareRoot3dB): left x cos, right x sin of (pan + 1) x pi/4. */
        void padsSetPan (PadChannel& ch, float pan) noexcept DSPCORE_NONBLOCKING
        {
            const auto angle = ((double) pan + 1.0) * juce::MathConstants<double>::pi * 0.25;
            ch.panL = (float) std::cos (angle);
            ch.panR = (float) std::sin (angle);
        }

        /** Advances the pad's smoothers one sample and pushes changed values to its sounding voices. */
        void padsAdvance (PadChannel& ch) noexcept DSPCORE_NONBLOCKING
        {
            if (ch.pitch.isSmoothing())
            {
                const auto factor = std::exp2 ((double) ch.pitch.getNextValue() / 12.0);

                for (auto& v : ch.voices)
                    if (v.active())
                        v.setPitchFactor (factor);
            }

            if (ch.cutoff.isSmoothing() || ch.resonance.isSmoothing())
            {
                const auto hz = ch.cutoff.getNextValue();
                const auto q = padsQ (ch.resonance.getNextValue());

                for (auto& v : ch.voices)
                    if (v.active())
                        v.setFilter (hz, q);
            }

            if (ch.pan.isSmoothing())
                padsSetPan (ch, ch.pan.getNextValue());
        }
    }

    //==============================================================================
    PadsDevice::PadsDevice (const PadsRefs& pads, const std::array<PadRefs, numPads>& pad, const SeqRefs& seqRefs, SampleStore& s)
        : padsRefs (pads), padRefs (pad), store (s), seq (seqRefs)
    {
    }

    void PadsDevice::prepare (double sampleRate, int maxBlock)
    {
        fs = sampleRate;
        blockCapacity = juce::jmax (1, maxBlock);
        blockLevel.assign ((size_t) blockCapacity, 1.0f);
        blockLofi.assign ((size_t) blockCapacity, 0.0f);

        padsLevel.reset (sampleRate, padsSmoothSeconds);
        lofiMix.reset (sampleRate, padsLofiSeconds);

        for (int p = 0; p < numPads; ++p)
        {
            auto& ch = channels[(size_t) p];

            for (auto* s : { &ch.level, &ch.cutoff })
                s->reset (sampleRate, padsSmoothSeconds);

            for (auto* s : { &ch.pan, &ch.pitch, &ch.resonance })
                s->reset (sampleRate, padsSmoothSeconds);

            ch.mute.reset (sampleRate, padsMuteSeconds);

            for (size_t v = 0; v < ch.voices.size(); ++v)
                ch.voices[v].prepare (sampleRate, maxBlock, store, v < 2 ? padsPlayReader (p, (int) v) : padsFadeReader (p));
        }

        seq.prepare (sampleRate);
        store.setAudioActive (true);
        reset();
    }

    void PadsDevice::reset() noexcept
    {
        seq.reset();
        padsLevel.setCurrentAndTargetValue (padsGain (padsRefs.level->get()));
        lofiMix.setCurrentAndTargetValue (padsRefs.lofi->get() ? 1.0f : 0.0f);

        for (int p = 0; p < numPads; ++p)
        {
            auto& ch = channels[(size_t) p];

            for (auto& v : ch.voices)
                v.stop();

            ch.role = { 0, 1, 2 };

            for (size_t v = 0; v < ch.voices.size(); ++v)
                ch.voices[v].setReaderIndex (v < 2 ? padsPlayReader (p, (int) v) : padsFadeReader (p));

            snapToParams (ch, padRefs[(size_t) p]);
        }
    }

    void PadsDevice::snapToParams (PadChannel& ch, const PadRefs& r) noexcept DSPCORE_NONBLOCKING
    {
        ch.level.setCurrentAndTargetValue (padsGain (r.level->get()));
        ch.pan.setCurrentAndTargetValue (r.pan->get());
        ch.pitch.setCurrentAndTargetValue (r.pitch->get());
        ch.cutoff.setCurrentAndTargetValue (r.cutoff->get());
        ch.resonance.setCurrentAndTargetValue (r.resonance->get());
        ch.mute.setCurrentAndTargetValue (r.mute->get() ? 0.0f : 1.0f);
        padsSetPan (ch, r.pan->get());
    }

    void PadsDevice::setTargets (PadChannel& ch, const PadRefs& r) noexcept DSPCORE_NONBLOCKING
    {
        ch.level.setTargetValue (padsGain (r.level->get()));
        ch.pan.setTargetValue (r.pan->get());
        ch.pitch.setTargetValue (r.pitch->get());
        ch.cutoff.setTargetValue (r.cutoff->get());
        ch.resonance.setTargetValue (r.resonance->get());
        ch.mute.setTargetValue (r.mute->get() ? 0.0f : 1.0f);
    }

    bool PadsDevice::channelActive (const PadChannel& ch) const noexcept DSPCORE_NONBLOCKING
    {
        return std::any_of (ch.voices.begin(), ch.voices.end(), [] (const PadVoice& v) { return v.active(); });
    }

    //==============================================================================
    void PadsDevice::process (juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi) noexcept DSPCORE_NONBLOCKING
    {
        audio.clear();
        seq.beginBlock (audio.getNumSamples());

        for (int offset = 0; offset < audio.getNumSamples(); offset += blockCapacity)
            processChunk (audio, midi, offset, juce::jmin (blockCapacity, audio.getNumSamples() - offset));

        seq.endBlock();
        store.audioBlockDone();
    }

    void PadsDevice::processChunk (juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi, int offset, int count) noexcept DSPCORE_NONBLOCKING
    {
        for (int p = 0; p < numPads; ++p)
            if (channelActive (channels[(size_t) p]))
                setTargets (channels[(size_t) p], padRefs[(size_t) p]);

        padsLevel.setTargetValue (padsGain (padsRefs.level->get()));
        lofiMix.setTargetValue (padsRefs.lofi->get() ? 1.0f : 0.0f);

        for (int i = 0; i < count; ++i)
        {
            blockLevel[(size_t) i] = padsLevel.getNextValue();
            blockLofi[(size_t) i] = lofiMix.getNextValue();
        }

        auto pos = offset;

        for (auto it = midi.findNextSamplePosition (offset); it != midi.end(); ++it)
        {
            const auto event = *it;

            if (event.samplePosition >= offset + count)
                break;

            pos = renderUntil (audio, pos, event.samplePosition, offset);
            handleMidi (event);
        }

        renderUntil (audio, pos, offset + count, offset);
    }

    /** Renders [from, to), starting the sequencer's events in it at their samples. MIDI at `to` comes
        before sequencer events at `to` (ruling 5): spec 2.2 "MIDI events are applied at their sample offset in
        the block", and spec 3.4 note repeat fires "on every later grid line", so a press on a line's sample
        does not also repeat there, and a release on it ends the hold before the line. */
    int PadsDevice::renderUntil (juce::AudioBuffer<float>& audio, int from, int to, int offset) noexcept DSPCORE_NONBLOCKING
    {
        SeqEvent e;

        while (seq.next (to, e))
        {
            const auto at = juce::jmax (from, e.sample);
            renderRange (audio, from, at, offset);
            trigger (e.pad, e.velocity);
            from = at;
        }

        renderRange (audio, from, to, offset);
        return to;
    }

    void PadsDevice::renderRange (juce::AudioBuffer<float>& audio, int from, int to, int offset) noexcept DSPCORE_NONBLOCKING
    {
        if (to <= from)
            return;

        for (int p = 0; p < numPads; ++p)
            if (channelActive (channels[(size_t) p]))
                renderPad (p, audio, from, to, offset);
    }

    void PadsDevice::renderPad (int pad, juce::AudioBuffer<float>& audio, int from, int to, int offset) noexcept DSPCORE_NONBLOCKING
    {
        auto& ch = channels[(size_t) pad];
        auto* left = audio.getWritePointer (0);
        auto* right = audio.getNumChannels() > 1 ? audio.getWritePointer (1) : nullptr;

        for (int i = from; i < to; ++i)
        {
            padsAdvance (ch);
            const auto lofi = blockLofi[(size_t) (i - offset)];
            StereoFrame sum;

            for (auto& v : ch.voices)
                if (v.active())
                {
                    const auto f = v.process (lofi);
                    sum.l += f.l;
                    sum.r += f.r;
                }

            const auto gain = ch.level.getNextValue() * raisedCosine (ch.mute.getNextValue()) * blockLevel[(size_t) (i - offset)];
            left[i] += sum.l * gain * ch.panL;

            if (right != nullptr)
                right[i] += sum.r * gain * ch.panR;
        }
    }

    //==============================================================================
    void PadsDevice::handleMidi (const juce::MidiMessageMetadata& event) noexcept DSPCORE_NONBLOCKING
    {
        const auto status = event.numBytes >= 3 ? event.data[0] & 0xF0 : 0;

        if (status != 0x90 && status != 0x80)
            return;

        const auto channel = (event.data[0] & 0x0F) + 1;
        const auto pad = (int) event.data[1] - padsFirstNote;

        if ((channel >= 2 && channel <= 4) || pad < 0 || pad >= numPads)   // spec 2.2: channels 2-4 belong to synths 1-3
            return;

        if (status == 0x80 || event.data[2] == 0)   // note-off (or note-on at velocity 0) ends a hold
        {
            seq.release (pad);
            return;
        }

        trigger (pad, event.data[2]);
        seq.press (pad, event.data[2], event.samplePosition);   // spec 3.4 note repeat: the first hit plays at once
    }

    void PadsDevice::chokeOthers (int pad) noexcept DSPCORE_NONBLOCKING
    {
        const auto group = chokeGroup[(size_t) pad];

        if (group == 0)
            return;

        for (int p = 0; p < numPads; ++p)
            if (p != pad && chokeGroup[(size_t) p] == group)
                for (auto& v : channels[(size_t) p].voices)
                    v.release();   // the 5 ms release of spec 3.1
    }

    int PadsDevice::acquirePlayingSlot (int pad) noexcept DSPCORE_NONBLOCKING
    {
        auto& ch = channels[(size_t) pad];

        for (int s = 0; s < PadChannel::numPlaying; ++s)
            if (! ch.voices[(size_t) ch.role[(size_t) s]].active())
                return s;

        // Both voices sound: the oldest fades out over 3 ms in the fade slot (spec 3.1); a fade
        // already running there is cut, which only happens on re-hits closer than 3 ms.
        const auto victim = ch.voices[(size_t) ch.role[0]].order <= ch.voices[(size_t) ch.role[1]].order ? 0 : 1;
        ch.voices[(size_t) ch.role[2]].stop();
        std::swap (ch.role[(size_t) victim], ch.role[2]);

        ch.voices[(size_t) ch.role[2]].setReaderIndex (padsFadeReader (pad));
        ch.voices[(size_t) ch.role[2]].steal();
        ch.voices[(size_t) ch.role[(size_t) victim]].setReaderIndex (padsPlayReader (pad, victim));
        return victim;
    }

    void PadsDevice::trigger (int pad, int velocity) noexcept DSPCORE_NONBLOCKING
    {
        if (pad < 0 || pad >= numPads || velocity <= 0)
            return;

        const auto* buffer = store.current (pad);
        auto& ch = channels[(size_t) pad];
        const auto& r = padRefs[(size_t) pad];

        if (buffer == nullptr)
            return;

        const auto frames = buffer->audio.getNumSamples();
        const auto startFrame = (double) r.start->get() / 100.0 * (double) frames;

        if (startFrame >= (double) frames)
            return;

        if (! channelActive (ch))
            snapToParams (ch, r);

        chokeOthers (pad);

        PadNote note;
        note.buffer = buffer;
        note.startFrame = startFrame;
        note.pitchFactor = std::exp2 ((double) ch.pitch.getCurrentValue() / 12.0);
        note.velocityGain = padsVelocityGain (velocity);
        note.attackSeconds = (double) r.attack->get() / 1000.0;
        note.decaySeconds = (double) r.decay->get() / 1000.0;
        note.wholeSample = r.decay->get() >= padsDecayMaxMs;
        note.cutoffHz = ch.cutoff.getCurrentValue();
        note.q = padsQ (ch.resonance.getCurrentValue());

        auto& voice = ch.voices[(size_t) ch.role[(size_t) acquirePlayingSlot (pad)]];
        voice.begin (note);
        voice.order = ++noteCounter;
        hits[(size_t) pad].fetch_add (1, std::memory_order_relaxed);
    }

    //==============================================================================
    int PadsDevice::numActive (int pad) const noexcept
    {
        const auto& v = channels[(size_t) pad].voices;
        return (int) std::count_if (v.begin(), v.end(), [] (const PadVoice& x) { return x.active(); });
    }

    bool PadsDevice::anyReleasing (int pad) const noexcept
    {
        const auto& v = channels[(size_t) pad].voices;
        return std::any_of (v.begin(), v.end(), [] (const PadVoice& x) { return x.active() && x.releasing(); });
    }

    const SampleBuffer* PadsDevice::voiceBuffer (int pad, int slot) const noexcept
    {
        const auto& ch = channels[(size_t) pad];
        return ch.voices[(size_t) ch.role[(size_t) slot]].buffer();
    }
}
