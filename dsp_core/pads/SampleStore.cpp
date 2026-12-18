namespace dspcore
{
    namespace
    {
        constexpr float storeTargetPeakDb = -6.0f;
        constexpr double storeEpsilon = 1.0e-9;
        constexpr double minFileRate = 8000.0, maxFileRate = 384000.0;

        /** Decodes the whole file: mono becomes two equal channels, anything wider keeps the first two.
            Non-finite samples become 0. A pad's peak is normalised to -6 dBFS (a silent file stays silent); the
            preview keeps the file's own level. */
        std::unique_ptr<SampleBuffer> storeDecode (juce::AudioFormatReader& reader, const juce::String& name, bool normalise)
        {
            const auto frames = (int) reader.lengthInSamples;
            const auto channels = juce::jlimit (1, 2, (int) reader.numChannels);

            juce::AudioBuffer<float> raw (channels, frames);
            raw.clear();

            if (! reader.read (&raw, 0, frames, 0, true, channels > 1))
                return nullptr;

            auto out = std::make_unique<SampleBuffer>();
            out->audio.setSize (2, frames);
            out->fileRate = reader.sampleRate;
            out->name = name;

            float peak = 0.0f;

            for (int c = 0; c < 2; ++c)
            {
                const auto* src = raw.getReadPointer (juce::jmin (c, channels - 1));
                auto* dst = out->audio.getWritePointer (c);

                for (int i = 0; i < frames; ++i)
                {
                    dst[i] = std::isfinite (src[i]) ? src[i] : 0.0f;
                    peak = juce::jmax (peak, std::abs (dst[i]));
                }
            }

            if (normalise && peak > 0.0f)
                out->audio.applyGain (juce::Decibels::decibelsToGain (storeTargetPeakDb) / peak);

            return out;
        }
    }

    SampleStore::SampleStore()
    {
        formats.registerBasicFormats();
    }

    SampleStore::~SampleStore()
    {
        // No audio runs now, so nothing can still be reading any buffer.
        drainRetired();

        for (auto& r : pending)
            delete r.buffer;

        for (auto& s : slots)
            delete s.exchange (nullptr);
    }

    LoadResult SampleStore::load (int pad, const juce::File& file)
    {
        if (pad < 0 || pad >= numPads)   // the preview slot is not a pad
            return refuse ("no such pad", 0.0, secondsLeft());

        return loadFromReader (pad, std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (file)),
                               file.getFileName());
    }

    LoadResult SampleStore::loadFromMemory (int pad, const void* data, size_t numBytes, const juce::String& name)
    {
        if (pad < 0 || pad >= numPads)
            return refuse ("no such pad", 0.0, secondsLeft());

        auto stream = std::make_unique<juce::MemoryInputStream> (data, numBytes, false);
        return loadFromReader (pad, std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (std::move (stream))), name);
    }

    LoadResult SampleStore::loadPreviewFromMemory (const void* data, size_t numBytes, const juce::String& name)
    {
        auto stream = std::make_unique<juce::MemoryInputStream> (data, numBytes, false);
        return loadFromReader (previewSlot, std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (std::move (stream))), name);
    }

    double SampleStore::memorySeconds (const void* data, size_t numBytes) const
    {
        auto stream = std::make_unique<juce::MemoryInputStream> (data, numBytes, false);
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (std::move (stream)));
        return reader != nullptr && reader->sampleRate > 0.0 ? (double) reader->lengthInSamples / reader->sampleRate : 0.0;
    }

    void SampleStore::unload (int pad)
    {
        if (pad < 0 || pad >= numPads)
            return;

        const juce::ScopedLock lock (loadLock);
        publish (pad, nullptr, 0.0);
    }

    void SampleStore::unloadPreview()
    {
        const juce::ScopedLock lock (loadLock);
        publish (previewSlot, nullptr, 0.0);
    }

    LoadResult SampleStore::refuse (const juce::String& reason, double needed, double remaining) const
    {
        return { false, reason, needed, remaining };
    }

    LoadResult SampleStore::loadFromReader (int pad, std::unique_ptr<juce::AudioFormatReader> reader, const juce::String& name)
    {
        if (pad < 0 || pad > previewSlot)
            return refuse ("no such pad", 0.0, secondsLeft());

        // Trust boundary: a header can lie about its rate. With the rate in 8k..384k, the 60 s check
        // below caps frames at 60 x rate <= 23.04 M before anything is allocated, so the int cast fits.
        if (reader == nullptr || reader->numChannels == 0
            || ! (reader->sampleRate >= minFileRate && reader->sampleRate <= maxFileRate))
            return refuse ("unreadable", 0.0, secondsLeft());

        const auto needed = (double) reader->lengthInSamples / reader->sampleRate;

        if (reader->lengthInSamples <= 0)
            return refuse ("empty", 0.0, secondsLeft());

        if (needed > maxFileSeconds)
            return refuse ("too long (max 60 s)", needed, secondsLeft());

        const juce::ScopedLock lock (loadLock);

        const auto remaining = juce::jmax (0.0, capSeconds - usedExcluding (pad));

        if (pad != previewSlot && capEnabled.load() && needed > remaining + storeEpsilon)
            return refuse ("over the 26 s limit", needed, remaining);

        auto fresh = storeDecode (*reader, name, pad != previewSlot);

        if (fresh == nullptr)
            return refuse ("unreadable", needed, remaining);

        publish (pad, fresh.release(), needed);
        return { true, {}, needed, secondsLeft() };
    }

    double SampleStore::usedExcluding (int pad) const
    {
        double used = 0.0;

        for (int i = 0; i < numPads; ++i)
            if (i != pad)
                used += padSeconds[(size_t) i].load();

        return used;
    }

    void SampleStore::publish (int pad, SampleBuffer* fresh, double seconds)
    {
        auto* old = slots[(size_t) pad].exchange (fresh);
        padSeconds[(size_t) pad].store (seconds);

        if (old != nullptr)
            retire (old);
    }

    void SampleStore::retire (SampleBuffer* buffer)
    {
        const Retired entry { buffer, epoch.load() };

        for (;;)
        {
            {
                const juce::ScopedLock lock (retiredLock);   // the FIFO is single-reader, and a full one is drained here

                if (const auto scope = retireFifo.write (1); scope.blockSize1 > 0)
                {
                    retireSlots[(size_t) scope.startIndex1] = entry;
                    return;
                }

                drainRetired();
            }
        }
    }

    void SampleStore::drainRetired()
    {
        const juce::ScopedLock lock (retiredLock);

        const auto scope = retireFifo.read (retireFifo.getNumReady());
        scope.forEach ([this] (int i) { pending.push_back (retireSlots[(size_t) i]); });
    }

    const SampleBuffer* SampleStore::current (int pad) const noexcept DSPCORE_NONBLOCKING
    {
        return pad >= 0 && pad < numPads ? slots[(size_t) pad].load() : nullptr;
    }

    const SampleBuffer* SampleStore::currentPreview() const noexcept DSPCORE_NONBLOCKING
    {
        return slots[(size_t) previewSlot].load();
    }

    void SampleStore::setReader (int reader, const SampleBuffer* buffer) noexcept DSPCORE_NONBLOCKING
    {
        if (reader >= 0 && reader < kMaxReaders)
            readers[(size_t) reader].store (buffer);
    }

    void SampleStore::audioBlockDone() noexcept DSPCORE_NONBLOCKING
    {
        epoch.fetch_add (1);
    }

    void SampleStore::collectGarbage()
    {
        const juce::ScopedLock lock (retiredLock);
        drainRetired();

        const auto now = epoch.load();
        const auto waitForBlocks = audioActive.load();

        auto inUse = [this] (const SampleBuffer* b)
        {
            return std::any_of (readers.begin(), readers.end(), [b] (const auto& r) { return r.load() == b; });
        };

        pending.erase (std::remove_if (pending.begin(), pending.end(), [&] (const Retired& r)
        {
            if ((waitForBlocks && now < r.epoch + 2) || inUse (r.buffer))
                return false;

            delete r.buffer;
            return true;
        }), pending.end());
    }

    void SampleStore::setAudioActive (bool on) noexcept
    {
        audioActive.store (on);
    }

    double SampleStore::secondsUsed() const
    {
        return usedExcluding (-1);
    }

    double SampleStore::secondsLeft() const
    {
        return juce::jmax (0.0, capSeconds - secondsUsed());
    }

    void SampleStore::setCapEnabled (bool on)
    {
        capEnabled.store (on);
    }
}
