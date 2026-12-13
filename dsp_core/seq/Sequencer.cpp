namespace dspcore
{
    namespace
    {
        /** seq_repeat choices (spec 3.4) as grid spacings in 16ths, num / den:
            Off, 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32. */
        struct SeqRate { int num, den; };
        constexpr std::array<SeqRate, 7> seqRates { { { 0, 1 }, { 4, 1 }, { 2, 1 }, { 4, 3 }, { 1, 1 }, { 2, 3 }, { 1, 2 } } };
        constexpr int seqRateSixteenth = 4;   // spec 3.4: swing applies to 1/16 repeats only
        constexpr int64_t seqPair = 2, seqBar = 16;

        int64_t seqCeilToMultiple (double q, int64_t period) noexcept DSPCORE_NONBLOCKING
        {
            return (int64_t) std::ceil (q / (double) period) * period;
        }

        /** Spec 3.4: offset = (2s - 1) x T16 with s = seq_swing / 100; returned in 16ths. */
        double seqSwingFraction (double swingPct) noexcept DSPCORE_NONBLOCKING { return 2.0 * (swingPct / 100.0) - 1.0; }
    }

    //==============================================================================
    void Sequencer::Latched::set (double value, double position16, int64_t period) noexcept DSPCORE_NONBLOCKING
    {
        if (juce::exactlyEqual (value, next))
            return;

        if (position16 >= (double) from)   // the pending value has begun: it becomes the current one
            cur = next;

        next = value;
        from = seqCeilToMultiple (position16, period);
    }

    void Sequencer::Latched::snap (double value) noexcept DSPCORE_NONBLOCKING
    {
        cur = next = value;
        from = std::numeric_limits<int64_t>::min();
    }

    //==============================================================================
    Sequencer::Sequencer (const SeqRefs& r) : refs (r) {}

    void Sequencer::prepare (double sampleRate)
    {
        clk.prepare (sampleRate);
        reset();
    }

    void Sequencer::reset() noexcept
    {
        clk.setInternal ((double) refs.tempo->get(), refs.play->get());
        clk.reset();
        held = {};
        nextStep = nextLine = 0;
        stepPad = linePad = 0;
        blockStart = 0;
        blockLength = 0;
        rate = refs.repeat->getIndex();
        swing.snap ((double) refs.swing->get());
        length.snap ((double) refs.length->get());
    }

    bool Sequencer::setPattern (int pad, const Pattern& velocities)
    {
        if (pad < 0 || pad >= numPads)
            return false;

        auto& slot = slots[(size_t) pad];
        auto& steps = slot.buffers[(size_t) slot.back];

        for (size_t i = 0; i < velocities.size(); ++i)
            steps[i] = (uint8_t) juce::jmin<int> (velocities[i], 127);

        stored[(size_t) pad] = steps;
        slot.back = slot.middle.exchange (slot.back | PatternSlot::fresh, std::memory_order_acq_rel) & 3;
        return true;
    }

    void Sequencer::drainPatterns() noexcept DSPCORE_NONBLOCKING
    {
        for (size_t pad = 0; pad < slots.size(); ++pad)
        {
            auto& slot = slots[pad];

            if ((slot.middle.load (std::memory_order_acquire) & PatternSlot::fresh) == 0)
                continue;

            slot.front = slot.middle.exchange (slot.front, std::memory_order_acq_rel) & 3;
            patterns[pad] = slot.buffers[(size_t) slot.front];
        }
    }

    //==============================================================================
    void Sequencer::beginBlock (int numSamples) noexcept DSPCORE_NONBLOCKING
    {
        blockLength = numSamples;
        drainPatterns();
        clk.setInternal ((double) refs.tempo->get(), refs.play->get());
        clk.beginBlock (numSamples);
        readParams();
    }

    void Sequencer::readParams() noexcept DSPCORE_NONBLOCKING
    {
        const auto restart = clk.resynced();
        const auto nudge = clk.nudged();
        const auto q = clk.position16();

        if (restart)
        {
            swing.snap ((double) refs.swing->get());
            length.snap ((double) refs.length->get());
        }
        else
        {
            swing.set ((double) refs.swing->get(), q, seqPair);     // spec 3.4: at the next pair of steps
            length.set ((double) refs.length->get(), q, seqBar);    // spec 3.4: at the next bar
        }

        const auto newRate = refs.repeat->getIndex();               // spec 3.4: immediate
        const auto rateChanged = newRate != rate;
        rate = newRate;

        const auto find = restart ? Find::fresh : (nudge ? Find::keepAhead : Find::no);
        findPointers (find, rateChanged ? Find::fresh : find);
    }

    /** Puts the step and line pointers on the first grid position at or after this block's first sample.
        keepAhead leaves a pointer alone when it is already further on, so a host that jitters back or stalls
        never replays a step (no flam). |position| <= 4e12 16ths (Clock's ppq bound), so the casts cannot overflow. */
    void Sequencer::findPointers (Find steps, Find lines) noexcept DSPCORE_NONBLOCKING
    {
        const auto q = clk.position16();

        if (steps != Find::no)
        {
            auto j = (int64_t) std::floor (q) - 1;

            while (stepSample (j) < 0)
                ++j;

            if (steps == Find::fresh || j > nextStep)
            {
                nextStep = j;
                stepPad = 0;
            }
        }

        if (lines != Find::no && rate != 0)
        {
            const auto r = seqRates[(size_t) rate];
            auto u = (int64_t) std::floor (q * r.den / r.num) - 1;

            while (lineSample (u) < 0)
                ++u;

            if (lines == Find::fresh || u > nextLine)
            {
                nextLine = u;
                linePad = 0;
            }
        }
    }

    void Sequencer::endBlock() noexcept DSPCORE_NONBLOCKING
    {
        clk.endBlock();
        blockStart += blockLength;
    }

    //==============================================================================
    int64_t Sequencer::stepSample (int64_t step) const noexcept DSPCORE_NONBLOCKING
    {
        // 0-based odd steps are the spec's even (1-based) steps; they move by the swing of their pair.
        const auto odd = (step & 1) != 0;
        return clk.sampleOf ((double) step, odd ? seqSwingFraction (swing.at (step - 1)) : 0.0);
    }

    int64_t Sequencer::lineSample (int64_t line) const noexcept DSPCORE_NONBLOCKING
    {
        if (rate == seqRateSixteenth)
            return stepSample (line);

        const auto r = seqRates[(size_t) rate];
        return clk.sampleOf ((double) (line * r.num) / (double) r.den, 0.0);
    }

    bool Sequencer::next (int toSample, SeqEvent& out) noexcept DSPCORE_NONBLOCKING
    {
        constexpr auto never = std::numeric_limits<int64_t>::max();

        for (;;)
        {
            const auto stepAt = clk.running() ? stepSample (nextStep) : never;
            const auto lineAt = rate != 0 ? lineSample (nextLine) : never;
            const auto at = std::min (stepAt, lineAt);

            if (at >= toSample)
                return false;

            if (stepAt <= lineAt ? nextStepEvent (at, out) : nextLineEvent (at, out))
                return true;
        }
    }

    /** The next pad with a non-zero velocity at the current step; advances to the next step when none is left. */
    bool Sequencer::nextStepEvent (int64_t at, SeqEvent& out) noexcept DSPCORE_NONBLOCKING
    {
        const auto len = juce::jlimit<int64_t> (1, maxSteps, (int64_t) length.at (nextStep));
        // Spec 3.4: "The step index is floor(ppq x 4) mod seq_length", taken literally after a length change at
        // the bar (seq_length is "applied at the next bar"): the pattern is not restarted (ruling 4).
        const auto index = (int) (((nextStep % len) + len) % len);

        while (stepPad < numPads)
        {
            const auto pad = stepPad++;
            const auto velocity = (int) patterns[(size_t) pad][(size_t) index];

            if (velocity > 0)
            {
                out = { (int) at, pad, velocity, index };
                return true;
            }
        }

        ++nextStep;
        stepPad = 0;
        return false;
    }

    /** The next held pad pressed before the current repeat line; advances to the next line when none is left. */
    bool Sequencer::nextLineEvent (int64_t at, SeqEvent& out) noexcept DSPCORE_NONBLOCKING
    {
        const auto lineAbs = blockStart + at;

        while (linePad < numPads)
        {
            const auto pad = linePad++;

            if (held[(size_t) pad] && pressedAt[(size_t) pad] < lineAbs)   // spec 3.4: every *later* grid line
            {
                out = { (int) at, pad, heldVelocity[(size_t) pad], -1 };
                return true;
            }
        }

        ++nextLine;
        linePad = 0;
        return false;
    }

    //==============================================================================
    void Sequencer::press (int pad, int velocity, int sample) noexcept DSPCORE_NONBLOCKING
    {
        if (pad < 0 || pad >= numPads)
            return;

        held[(size_t) pad] = true;
        heldVelocity[(size_t) pad] = juce::jlimit (1, 127, velocity);
        pressedAt[(size_t) pad] = blockStart + sample;
    }

    void Sequencer::release (int pad) noexcept DSPCORE_NONBLOCKING
    {
        if (pad >= 0 && pad < numPads)
            held[(size_t) pad] = false;
    }
}
