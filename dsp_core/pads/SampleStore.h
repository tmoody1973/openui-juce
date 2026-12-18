#pragma once

namespace dspcore
{
    /** One decoded pad sample. Immutable once published: stereo (mono is copied to both
        channels), peak-normalised to -6 dBFS, at the file's own rate (the reader resamples). */
    struct SampleBuffer
    {
        SampleBuffer() { ++live(); }
        SampleBuffer (const SampleBuffer&) = delete;
        SampleBuffer& operator= (const SampleBuffer&) = delete;
        ~SampleBuffer() { --live(); }

        juce::AudioBuffer<float> audio;
        double fileRate = 44100.0;
        juce::String name;

        /** Buffers alive right now. A test aid for the reclamation rules. */
        static std::atomic<int>& live() noexcept
        {
            static std::atomic<int> count { 0 };
            return count;
        }
    };

    struct LoadResult
    {
        bool ok = false;
        juce::String reason;          // empty when ok; else "unreadable", "too long (max 60 s)", "empty", "over the 26 s limit"
        double neededSeconds = 0.0;   // frames / file rate of the whole decoded file
        double remainingSeconds = 0.0;
    };

    /** The 16 pad samples (spec 4 and 5). load*() run on a loader thread, never the audio thread;
        they publish with an atomic pointer exchange. The audio thread uses current(), setReader()
        and audioBlockDone() only; none of them locks or allocates.

        Reclamation: a voice can play a retired buffer for many blocks, so a retired buffer is freed
        only when (a) at least two audio blocks have finished since it was retired and (b) no reader
        slot still names it. collectGarbage() (message thread) does the freeing. */
    class SampleStore
    {
    public:
        static constexpr int kMaxReaders = 64;
        static constexpr double capSeconds = 26.0;
        static constexpr double maxFileSeconds = 60.0;

        SampleStore();
        ~SampleStore();

        /** The preview player's slot (Amendment 15): one more buffer beside the 16 pads, published and retired the
            same way, but never normalised, never counted toward the 26 s limit and never saved. */
        static constexpr int previewSlot = numPads;

        /** pad is 0-based. Loads are serialised; any non-audio thread may call. */
        LoadResult load (int pad, const juce::File& file);
        LoadResult loadFromMemory (int pad, const void* data, size_t numBytes, const juce::String& name);

        /** Decodes `data` as a library sample into the preview slot: the file's own samples at the file's own level
            (mono copied to both channels). Loader thread. */
        LoadResult loadPreviewFromMemory (const void* data, size_t numBytes, const juce::String& name);

        /** Length of an encoded sound in seconds, from its header alone; 0 if it cannot be read. Any thread. */
        double memorySeconds (const void* data, size_t numBytes) const;

        /** Empties a pad (its buffer is retired as a replaced one is). Serialised with the loads. */
        void unload (int pad);

        /** Empties the preview slot; the player fades out and stops. Serialised with the loads. */
        void unloadPreview();

        /** Audio thread. Null when the pad has no sample. */
        const SampleBuffer* current (int pad) const noexcept DSPCORE_NONBLOCKING;

        /** Audio thread. The preview slot's buffer; null when empty. Read it and name it with setReader() in one block. */
        const SampleBuffer* currentPreview() const noexcept DSPCORE_NONBLOCKING;

        /** Audio thread: a voice posts the buffer it is playing (nullptr when idle).
            READER CONTRACT: a voice must call setReader (i, buffer) with the pointer it got from
            current() in the SAME audio block it read it, before audioBlockDone() for that block,
            and setReader (i, nullptr) when it stops. Reclamation (the +2 epoch rule) relies on it. */
        void setReader (int reader, const SampleBuffer* buffer) noexcept DSPCORE_NONBLOCKING;

        /** Audio thread, once at the end of every block, after that block's setReader calls. */
        void audioBlockDone() noexcept DSPCORE_NONBLOCKING;

        /** Message thread: frees every retired buffer that is safe to free. While audio is not
            active (see setAudioActive) the epoch never advances, so it frees any retired buffer no
            reader slot names, without waiting for blocks. */
        void collectGarbage();

        /** True while an audio callback is running blocks (the epoch advances). Default false; a
            device sets it in prepare, and the processor clears it in releaseResources. */
        void setAudioActive (bool) noexcept;

        double secondsUsed() const;
        double secondsLeft() const;     // max (0, 26 - used), whether or not the limit is on
        void setCapEnabled (bool);      // never unloads anything; message thread (one atomic store; the loader reads it)
        bool isCapEnabled() const noexcept { return capEnabled.load(); }

    private:
        struct Retired { SampleBuffer* buffer = nullptr; uint64_t epoch = 0; };
        static constexpr int retireFifoSize = 64;

        LoadResult loadFromReader (int pad, std::unique_ptr<juce::AudioFormatReader>, const juce::String& name);
        LoadResult refuse (const juce::String& reason, double needed, double remaining) const;
        double usedExcluding (int pad) const;
        void publish (int pad, SampleBuffer* fresh, double seconds);
        void retire (SampleBuffer*);
        void drainRetired();

        mutable juce::AudioFormatManager formats;   // createReaderFor () is not const; it only reads the format list
        std::array<std::atomic<SampleBuffer*>, numPads + 1> slots {};   // the pads, then the preview slot
        std::array<std::atomic<double>, numPads + 1> padSeconds {};   // the preview slot's entry is never summed
        std::array<std::atomic<const SampleBuffer*>, kMaxReaders> readers {};
        std::atomic<uint64_t> epoch { 0 };
        std::atomic<bool> capEnabled { false };
        std::atomic<bool> audioActive { false };

        juce::CriticalSection loadLock;      // one load at a time; never taken on the audio thread
        juce::CriticalSection retiredLock;   // guards the FIFO's read side and `pending`
        juce::AbstractFifo retireFifo { retireFifoSize };
        std::array<Retired, retireFifoSize> retireSlots {};
        std::vector<Retired> pending;
    };
}
