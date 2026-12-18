namespace dspcore
{
    namespace
    {
        constexpr double padVoiceCutoffCeiling = 0.45;   // spec 3.1: cutoff <= 0.45 fs

        /** 4-point, 3rd-order Hermite (Catmull-Rom form) through y0..y1 at fraction f. */
        inline float padVoiceHermite (float ym1, float y0, float y1, float y2, float f) noexcept DSPCORE_NONBLOCKING
        {
            const auto c1 = 0.5f * (y1 - ym1);
            const auto c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
            const auto c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
            return ((c3 * f + c2) * f + c1) * f + y0;
        }

        inline float padVoiceAt (const float* data, int frames, int i) noexcept DSPCORE_NONBLOCKING
        {
            return (i >= 0 && i < frames) ? data[i] : 0.0f;
        }
    }

    //==============================================================================
    void SampleReader::start (const SampleBuffer* buffer, double startFrame, double stepFrames) noexcept DSPCORE_NONBLOCKING
    {
        buf = buffer;
        frames = buffer != nullptr ? buffer->audio.getNumSamples() : 0;
        pos = startFrame;
        step = stepFrames;
    }

    void SampleReader::stop() noexcept DSPCORE_NONBLOCKING
    {
        buf = nullptr;
        frames = 0;
    }

    bool SampleReader::finished() const noexcept DSPCORE_NONBLOCKING
    {
        return buf == nullptr || pos >= (double) frames;
    }

    double SampleReader::remaining() const noexcept DSPCORE_NONBLOCKING
    {
        return finished() ? 0.0 : ((double) frames - pos) / step;
    }

    StereoFrame SampleReader::next() noexcept DSPCORE_NONBLOCKING
    {
        if (finished())
            return {};

        const auto i = (int) pos;
        const auto f = (float) (pos - (double) i);
        const auto* left = buf->audio.getReadPointer (0);
        const auto* right = buf->audio.getReadPointer (1);

        const StereoFrame out { padVoiceHermite (padVoiceAt (left, frames, i - 1), padVoiceAt (left, frames, i),
                                                 padVoiceAt (left, frames, i + 1), padVoiceAt (left, frames, i + 2), f),
                                padVoiceHermite (padVoiceAt (right, frames, i - 1), padVoiceAt (right, frames, i),
                                                 padVoiceAt (right, frames, i + 1), padVoiceAt (right, frames, i + 2), f) };
        pos += step;
        return out;
    }

    //==============================================================================
    void PadVoice::prepare (double sampleRate, int maxBlock, SampleStore& samples, int index)
    {
        fs = sampleRate;
        store = &samples;
        readerIndex = index;
        cutoffCeiling = (float) (padVoiceCutoffCeiling * sampleRate);
        fadeSteps = juce::jmax (1, juce::roundToInt (stealFadeSeconds * sampleRate));
        endFadeSamples = juce::jmax (1.0, releaseSeconds * sampleRate);

        filter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        filter.prepare ({ sampleRate, (juce::uint32) juce::jmax (1, maxBlock), 2 });
        envelope.prepare (sampleRate);

        for (auto& h : hold)
            h.prepare (sampleRate);

        stop();
    }

    void PadVoice::setReaderIndex (int index) noexcept DSPCORE_NONBLOCKING
    {
        const auto* b = reader.buffer();

        // A voice with no buffer owns no slot: moving it must not clear a slot another voice just posted.
        if (store != nullptr && b != nullptr)
        {
            store->setReader (index, b);        // name it under the new slot first,

            if (index != readerIndex)
                store->setReader (readerIndex, nullptr);   // then drop the old one: never unnamed
        }

        readerIndex = index;
    }

    void PadVoice::begin (const PadNote& note) noexcept DSPCORE_NONBLOCKING
    {
        stop();

        fileRatio = note.buffer->fileRate / fs;
        reader.start (note.buffer, note.startFrame, fileRatio * note.pitchFactor);
        setFilter (note.cutoffHz, note.q);
        filter.reset();

        for (auto& h : hold)
            h.reset();

        velocityGain = note.velocityGain;
        envelope.noteOn (note.attackSeconds, note.decaySeconds, note.wholeSample ? 1.0f : 0.0f);

        isActive = true;
        isFading = isReleasing = heardEnvelope = false;
        fadeCounter = 0;

        if (store != nullptr)
            store->setReader (readerIndex, note.buffer);   // READER CONTRACT: same block as current()
    }

    void PadVoice::release() noexcept DSPCORE_NONBLOCKING
    {
        if (isActive && ! isReleasing)
        {
            envelope.noteOff (releaseSeconds);
            isReleasing = true;
        }
    }

    void PadVoice::steal() noexcept DSPCORE_NONBLOCKING
    {
        if (! isActive)
            return;

        isFading = true;
        fadeCounter = 0;
    }

    void PadVoice::stop() noexcept DSPCORE_NONBLOCKING
    {
        if (store != nullptr)
            store->setReader (readerIndex, nullptr);

        reader.stop();
        envelope.reset();
        isActive = isFading = isReleasing = false;
    }

    void PadVoice::setPitchFactor (double factor) noexcept DSPCORE_NONBLOCKING
    {
        reader.setStep (fileRatio * factor);
    }

    void PadVoice::setFilter (float cutoffHz, float q) noexcept DSPCORE_NONBLOCKING
    {
        filter.setCutoffFrequency (juce::jlimit (1.0f, cutoffCeiling, cutoffHz));
        filter.setResonance (q);
    }

    StereoFrame PadVoice::process (float lofiMix) noexcept DSPCORE_NONBLOCKING
    {
        if (! isActive)
            return {};

        // Amendment 12: a voice that reaches its sample's end before its envelope ends fades out over the last
        // 5 ms of the region (raised cosine), so it does not stop at full level. The count is in output samples at
        // the current rate, read before this frame is taken.
        const auto endGain = raisedCosine ((float) (source->remaining() / endFadeSamples));
        auto s = source->next();

        if (lofiMix > 0.0f)
        {
            const auto wetL = quantise12 (hold[0].process (s.l)), wetR = quantise12 (hold[1].process (s.r));
            s.l += lofiMix * (wetL - s.l);
            s.r += lofiMix * (wetR - s.r);
        }

        s.l = filter.processSample (0, s.l);
        s.r = filter.processSample (1, s.r);

        const auto env = envelope.next();
        auto gain = env * velocityGain * endGain;

        if (isFading)
        {
            ++fadeCounter;   // linear 1 -> 0 over exactly fadeSteps samples; an integer count, no float drift
            fadeGain = juce::jmax (0.0f, 1.0f - (float) ((double) fadeCounter / (double) fadeSteps));
            gain *= fadeGain;
        }

        heardEnvelope = heardEnvelope || env > 0.0f;
        const auto over = source->finished() || ! envelope.active() || (heardEnvelope && env <= 0.0f)
                          || (isFading && fadeCounter >= fadeSteps);

        const StereoFrame out { s.l * gain, s.r * gain };

        if (over)
            stop();

        return out;
    }
}
