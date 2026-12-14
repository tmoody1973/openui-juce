namespace dspcore
{
    namespace
    {
        // A host ppq further than this from where the last block predicted it is a relocation (loop, locate):
        // the sequencer re-finds its place instead of playing the steps in between (Review Focus 4).
        constexpr double clockJumpSamples = 1.0;

        // Host tempos outside this range are treated as no tempo: a 0, infinite or NaN BPM would put every
        // step on one sample and never let the sequencer leave the block.
        constexpr double clockMinHostBpm = 1.0, clockMaxHostBpm = 1000.0;

        // A host ppq beyond this (about 2.6 million hours at 120 BPM) is treated as no host clock: step indices
        // are cast to int64 and must not come near overflow.
        constexpr double clockMaxHostPpq = 1.0e12;
    }

    void Clock::prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        reset();
    }

    void Clock::reset() noexcept
    {
        now = origin = 0;
        q0 = expectedQ0 = 0.0;
        host = wasHost = stepsOn = wasPlay = started = false;
        jump = Jump::none;
        blockLength = 0;
        bpmInUse.store (internalBpm, std::memory_order_relaxed);
    }

    void Clock::setHost (std::optional<double> ppq, std::optional<double> bpm, bool playing) noexcept DSPCORE_NONBLOCKING
    {
        hostPpq = ppq;
        hostBpm = bpm;
        hostPlaying = playing;
    }

    void Clock::setInternal (double bpm, bool play) noexcept DSPCORE_NONBLOCKING
    {
        internalBpm = bpm;
        internalPlay = play;
    }

    void Clock::beginBlock (int numSamples) noexcept DSPCORE_NONBLOCKING
    {
        blockLength = numSamples;
        jump = Jump::none;
        host = hostPlaying && hostPpq.has_value() && std::isfinite (*hostPpq)   // spec 3.4: follow the host while it plays
               && std::abs (*hostPpq) <= clockMaxHostPpq;
        const auto transport = hostPlaying || hostPpq.has_value();   // see running()
        stepsOn = transport ? hostPlaying : internalPlay;

        if (host)
            beginHost();
        else
            beginInternal();

        wasHost = host;
        wasPlay = stepsOn;
        started = true;
    }

    void Clock::beginHost() noexcept DSPCORE_NONBLOCKING
    {
        // A host that plays without a usable tempo leaves seq_tempo in charge of the step length.
        const auto usable = hostBpm.has_value() && *hostBpm >= clockMinHostBpm && *hostBpm <= clockMaxHostBpm;
        const auto bpm = usable ? *hostBpm : internalBpm;
        hostT16 = seqT16 (fs, bpm);
        const auto previous = q0;
        q0 = *hostPpq * 4.0;   // spec 3.4: step index = floor(ppq x 4)

        if (! wasHost)
        {
            jump = Jump::restart;
        }
        else if (const auto offBy = (q0 - expectedQ0) * hostT16; std::abs (offBy) > clockJumpSamples)   // samples
        {
            const auto stalled = std::abs (q0 - previous) * hostT16 <= clockJumpSamples;
            jump = offBy <= -hostT16 && ! stalled ? Jump::restart : Jump::nudge;   // back a 16th or more: a locate
        }

        bpmInUse.store (bpm, std::memory_order_relaxed);
    }

    void Clock::beginInternal() noexcept DSPCORE_NONBLOCKING
    {
        // Spec 3.4 table: seq_play "starts at step 1"; so does a host that plays with no usable ppq. Leaving the
        // host's clock restarts the counter at step 1; whether steps then play is running()'s call (a host that
        // stopped keeps them silent). While nothing plays the counter still runs from its origin (the last reset
        // or play start), because "The repeat uses the sequencer clock even when seq_play is off" (ruling 2).
        if (! started || wasHost || (stepsOn && ! wasPlay))
        {
            restartInternal();
        }
        else
        {
            q0 = internalPosition();
            const auto pendingStarted = q0 >= nextFrom;

            if (pendingStarted)
                cur = next;

            if (! juce::exactlyEqual (internalBpm, next.bpm))   // spec 3.4 table: tempo is applied at the next 16th
            {
                const auto from = pendingStarted ? std::ceil (q0) : nextFrom;
                next = { from, cur.at (from), seqT16 (fs, internalBpm), internalBpm };
                nextFrom = from;
            }
        }

        bpmInUse.store (segmentFor (q0).bpm, std::memory_order_relaxed);
    }

    void Clock::restartInternal() noexcept DSPCORE_NONBLOCKING
    {
        origin = now;
        q0 = 0.0;
        cur = next = { 0.0, 0.0, seqT16 (fs, internalBpm), internalBpm };
        nextFrom = 0.0;
        jump = Jump::restart;
    }

    double Clock::internalPosition() const noexcept DSPCORE_NONBLOCKING
    {
        const auto elapsed = (double) (now - origin);
        const auto& s = elapsed >= next.offset ? next : cur;
        return s.pos16 + (elapsed - s.offset) / s.t16;
    }

    void Clock::endBlock() noexcept DSPCORE_NONBLOCKING
    {
        now += blockLength;

        if (host)
            expectedQ0 = q0 + (double) blockLength / hostT16;
    }

    int64_t Clock::sampleOf (double unswung16, double swingFraction) const noexcept DSPCORE_NONBLOCKING
    {
        if (host)   // spec 3.4: from the host's ppq, +-1 sample
            return seqRoundHalfUp ((unswung16 - q0) * hostT16 + swingFraction * hostT16);

        // Spec 3.4 formula from the origin: round((k - 1) x T16 + offset) + start, exact.
        const auto& s = segmentFor (unswung16);
        return origin + seqRoundHalfUp (s.at (unswung16) + swingFraction * s.t16) - now;
    }
}
