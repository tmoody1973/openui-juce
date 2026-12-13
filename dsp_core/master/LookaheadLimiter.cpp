namespace dspcore
{
    namespace
    {
        constexpr double limiterReleaseSeconds = 0.100, limiterFadeSeconds = 0.010;   // spec 3.5
    }

    /** Pushes sample i, drops values no larger than v from the back and indices older than the window from the
        front; returns the window's maximum. Each index is pushed once and popped at most once: O(1) amortised. */
    float LookaheadLimiter::MaxQueue::push (int64_t i, float v, int windowLength) noexcept DSPCORE_NONBLOCKING
    {
        const auto capacity = (int) value.size();

        while (count > 0 && value[(size_t) ((head + count - 1) % capacity)] <= v)
            --count;

        const auto back = (size_t) ((head + count) % capacity);
        value[back] = v;
        index[back] = i;
        ++count;

        while (index[(size_t) head] <= i - windowLength)
        {
            head = (head + 1) % capacity;
            --count;
        }

        return value[(size_t) head];
    }

    void LookaheadLimiter::prepare (double sampleRate)
    {
        lookahead = juce::jmax (1, lookaheadSamples (sampleRate));
        fadeLength = juce::jmax (1, (int) std::lround (limiterFadeSeconds * sampleRate));
        release = (float) (1.0 - std::exp (-1.0 / (limiterReleaseSeconds * sampleRate)));
        ceiling = juce::Decibels::decibelsToGain ((float) ceilingDb);

        window.value.assign ((size_t) lookahead + 2, 0.0f);   // at most L + 2 during a push (L + 1 after it)
        window.index.assign ((size_t) lookahead + 2, 0);
        boxRing.assign ((size_t) lookahead + 1, 1.0f);

        for (auto& d : delay)
            d.assign ((size_t) lookahead, 0.0f);

        reset();
    }

    void LookaheadLimiter::reset() noexcept
    {
        window.clear();
        std::fill (boxRing.begin(), boxRing.end(), 1.0f);
        boxSum = (double) boxRing.size();
        boxPos = delayPos = 0;
        sampleIndex = 0;
        gain = 1.0f;

        for (auto& d : delay)
            std::fill (d.begin(), d.end(), 0.0f);

        setEnabled (enabled, true);
    }

    void LookaheadLimiter::setEnabled (bool on, bool immediately) noexcept DSPCORE_NONBLOCKING
    {
        const auto target = on ? 1.0f : 0.0f;

        if (immediately)
        {
            mix = mixFrom = mixTo = target;
            fadePosition = fadeLength;
        }
        else if (! juce::exactlyEqual (target, mixTo))
        {
            mixFrom = mix;
            mixTo = target;
            fadePosition = 0;
        }

        enabled = on;
    }

    /** The box sum, recomputed exactly each time the ring wraps so rounding never accumulates (O(1) amortised). */
    void LookaheadLimiter::resumBox() noexcept DSPCORE_NONBLOCKING
    {
        boxSum = 0.0;

        for (auto v : boxRing)
            boxSum += (double) v;
    }

    float LookaheadLimiter::nextGain (float peak) noexcept DSPCORE_NONBLOCKING
    {
        const auto windowMax = window.push (sampleIndex++, peak, lookahead + 1);
        const auto s = windowMax > ceiling ? ceiling / windowMax : 1.0f;

        boxSum += (double) s - (double) boxRing[(size_t) boxPos];
        boxRing[(size_t) boxPos] = s;

        if (++boxPos == (int) boxRing.size())
        {
            boxPos = 0;
            resumBox();
        }

        const auto target = (float) (boxSum / (double) boxRing.size());
        gain = target < gain ? target : gain + (target - gain) * release;
        return juce::jmin (gain, target);
    }

    /** The limiter's weight: a linear ramp of exactly fadeLength samples (sample k is from + (to - from)(k + 1)/n). */
    float LookaheadLimiter::nextMix() noexcept DSPCORE_NONBLOCKING
    {
        if (fadePosition < fadeLength)
        {
            ++fadePosition;
            mix = fadePosition == fadeLength ? mixTo
                                             : mixFrom + (mixTo - mixFrom) * (float) fadePosition / (float) fadeLength;
        }

        return mix;
    }

    void LookaheadLimiter::process (juce::AudioBuffer<float>& audio) noexcept DSPCORE_NONBLOCKING
    {
        const auto channels = juce::jmin (2, audio.getNumChannels());
        auto* const* data = audio.getArrayOfWritePointers();

        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            auto peak = 0.0f;

            for (int ch = 0; ch < channels; ++ch)
                peak = juce::jmax (peak, std::abs (data[ch][i]));

            const auto g = nextGain (peak);
            const auto w = nextMix();
            const auto applied = w * g + (1.0f - w);

            for (int ch = 0; ch < channels; ++ch)
            {
                auto& slot = delay[(size_t) ch][(size_t) delayPos];
                const auto delayed = slot;
                slot = data[ch][i];
                data[ch][i] = delayed * applied;
            }

            delayPos = (delayPos + 1) % lookahead;
        }
    }
}
