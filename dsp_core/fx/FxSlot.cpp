namespace dspcore
{
    namespace
    {
        constexpr double fxSlotFadeSeconds = 0.020, fxSlotBypassSeconds = 0.010;   // spec 4
        constexpr double fxSlotSmoothSeconds = 0.020;                              // spec 3.3

        int fxSlotSamples (double seconds, double fs) noexcept { return (int) std::lround (seconds * fs); }
    }

    FxSlot::FxSlot (const FxRefs& r, std::span<const FxKindRow> kinds) : refs (r), table (kinds) {}

    void FxSlot::prepare (double sampleRate, int maxBlock)
    {
        fs = sampleRate;
        capacity = juce::jmax (1, maxBlock);
        const juce::dsp::ProcessSpec spec { fs, (juce::uint32) capacity, (juce::uint32) maxChannels };

        for (auto& e : engines)
            e.reset();

        int maxLatency = 0;

        for (const auto& row : table)
            if (row.make != nullptr && row.value >= 0 && row.value < numFxTypes)
            {
                auto& e = engines[(size_t) row.value];
                e = row.make();
                e->prepare (spec);
                maxLatency = juce::jmax (maxLatency, e->latencySamples());
            }

        // The slot delays the dry itself (so a type change can crossfade between two delays); the mixer's
        // wet latency stays 0, which makes it copy the dry unchanged (juce_DryWetMixer.cpp:126).
        dryDelay = std::make_unique<juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None>> (maxLatency);
        dryDelay->prepare (spec);
        mixer = std::make_unique<juce::dsp::DryWetMixer<float>> (0);
        mixer->setMixingRule (juce::dsp::DryWetMixingRule::linear);
        mixer->setRampLength (std::chrono::duration<double> (fxSlotFadeSeconds));
        mixer->prepare (spec);

        for (auto* b : { &wetBuffer, &oldBuffer, &dryBuffer })
            b->setSize (maxChannels, capacity);

        for (auto& s : smoothed)
            s.reset (fs, fxSlotSmoothSeconds);

        typeSamples = fxSlotSamples (fxSlotFadeSeconds, fs);
        bypassSamples = fxSlotSamples (fxSlotBypassSeconds, fs);
        initialiseState();
    }

    /** Message thread (prepare) and reset(): everything back to the parameters' current values, nothing fading. */
    void FxSlot::initialiseState() noexcept
    {
        activeType = refs.type->get();
        current = engineFor (activeType);
        previous = nullptr;

        for (auto& e : engines)
            if (e != nullptr)
                e->reset();

        for (size_t i = 0; i < smoothed.size(); ++i)
        {
            params[i] = refs.p[i]->get();
            smoothed[i].setCurrentAndTargetValue (params[i]);
        }

        current->setParams (params, tempo);
        lastMix = juce::jlimit (0.0f, 100.0f, refs.mix->get()) / 100.0f;
        lastBypass = refs.bypass->get();
        typeFade.snap (1.0f);
        bypassFade.snap (lastBypass ? 1.0f : 0.0f);

        if (mixer == nullptr)
            return;

        currentLatency = oldLatency = current->latencySamples();
        dryDelay->reset();
        mixer->setWetMixProportion (lastMix);
        mixer->reset();
        reportedLatency.store (current->latencySamples());
    }

    void FxSlot::reset() noexcept
    {
        initialiseState();
    }

    FxEngine* FxSlot::engineFor (int type) noexcept DSPCORE_NONBLOCKING
    {
        if (type >= 0 && type < numFxTypes && engines[(size_t) type] != nullptr)
            return engines[(size_t) type].get();

        return &passThrough;
    }

    /** A type change: crossfade into a freshly reset engine. Two values that both pass audio through
        (no engine) are the same path, so nothing fades. */
    void FxSlot::switchType (int type) noexcept DSPCORE_NONBLOCKING
    {
        activeType = type;
        auto* next = engineFor (type);

        if (next == current)
            return;

        previous = current;
        current = next;
        current->reset();
        const auto* row = findKindIn (table, type);
        fadeOutput = row != nullptr && row->levelDependent;

        for (size_t i = 0; i < smoothed.size(); ++i)   // the new engine starts at the parameters, not mid-glide
            smoothed[i].setCurrentAndTargetValue (refs.p[i]->get());

        oldLatency = currentLatency;
        currentLatency = current->latencySamples();
        reportedLatency.store (current->latencySamples());
        typeFade.snap (0.0f);
        typeFade.retarget (1.0f, typeSamples);
    }

    /** Reads every control at the start of a step: type, p-value targets, mix and bypass. */
    void FxSlot::updateControls() noexcept DSPCORE_NONBLOCKING
    {
        const auto wanted = refs.type->get();

        if (! typeFade.active() && wanted != activeType)   // a change during a crossfade waits for it to finish
            switchType (wanted);

        for (size_t i = 0; i < smoothed.size(); ++i)
            smoothed[i].setTargetValue (refs.p[i]->get());

        const auto mix = juce::jlimit (0.0f, 100.0f, refs.mix->get()) / 100.0f;

        if (! juce::exactlyEqual (mix, lastMix))
        {
            mixer->setWetMixProportion (mix);
            lastMix = mix;
        }

        const auto bypass = refs.bypass->get();

        if (bypass != lastBypass)
        {
            bypassFade.retarget (bypass ? 1.0f : 0.0f, bypassSamples);
            lastBypass = bypass;
        }
    }

    bool FxSlot::paramsGliding() const noexcept DSPCORE_NONBLOCKING
    {
        return std::any_of (smoothed.begin(), smoothed.end(), [] (const auto& s) { return s.isSmoothing(); });
    }

    /** The engine gets its p-values once per step: every sample while one glides (spec 1: per-sample grain;
        spec Amendment 11), every controlStep samples while all are still. */
    void FxSlot::advanceParams (int count) noexcept DSPCORE_NONBLOCKING
    {
        for (size_t i = 0; i < smoothed.size(); ++i)
            params[i] = smoothed[i].skip (count);

        current->setParams (params, tempo);
    }

    /** wet holds the current engine's faded contribution (input faded for a kind with memory, output faded for a
        level-dependent kind). Here the old engine fades out. */
    void FxSlot::applyType (juce::dsp::AudioBlock<float> wet, juce::dsp::AudioBlock<float> input, int count, bool fading) noexcept DSPCORE_NONBLOCKING
    {
        if (! fading)
            return;

        auto old = juce::dsp::AudioBlock<float> (oldBuffer).getSubsetChannelBlock (0, wet.getNumChannels()).getSubBlock (0, (size_t) count);
        old.copyFrom (input);
        previous->process (old);

        for (size_t ch = 0; ch < wet.getNumChannels(); ++ch)
        {
            auto* w = wet.getChannelPointer (ch);
            const auto* o = old.getChannelPointer (ch);

            for (int i = 0; i < count; ++i)
                w[i] += o[i] * (1.0f - typeGains[(size_t) i]);
        }

    }

    /** The dry signal delayed by the kind's latency. During a type change it is the old and new delays
        crossfaded with the same gains as the engines, so the dry path has no step either.
        pushSample then popSample, as DelayLine::process does (juce_DelayLine.h:149, :168); the read pointer
        advances once per sample, on the second read. */
    void FxSlot::delayDry (juce::dsp::AudioBlock<float> in, juce::dsp::AudioBlock<float> dry, int count, bool fading) noexcept DSPCORE_NONBLOCKING
    {
        for (size_t ch = 0; ch < in.getNumChannels(); ++ch)
        {
            const auto* src = in.getChannelPointer (ch);
            auto* dst = dry.getChannelPointer (ch);

            for (int i = 0; i < count; ++i)
            {
                dryDelay->pushSample ((int) ch, src[i]);

                if (fading)
                {
                    const auto o = dryDelay->popSample ((int) ch, (float) oldLatency, false);
                    const auto n = dryDelay->popSample ((int) ch, (float) currentLatency, true);
                    dst[i] = o * (1.0f - typeGains[(size_t) i]) + n * typeGains[(size_t) i];
                }
                else
                    dst[i] = dryDelay->popSample ((int) ch, (float) currentLatency, true);
            }
        }
    }

    /** wet holds the mixed signal. The bypass crossfade is wet <-> the delayed dry; settled off it is untouched. */
    void FxSlot::applyBypass (juce::dsp::AudioBlock<float> wet, juce::dsp::AudioBlock<float> dry, int count) noexcept DSPCORE_NONBLOCKING
    {
        if (! bypassFade.active() && juce::exactlyEqual (bypassFade.value, 0.0f))
            return;

        for (int i = 0; i < count; ++i)
            bypassGains[(size_t) i] = bypassFade.next();

        for (size_t ch = 0; ch < wet.getNumChannels(); ++ch)
        {
            auto* w = wet.getChannelPointer (ch);
            const auto* d = dry.getChannelPointer (ch);

            for (int i = 0; i < count; ++i)
                w[i] = w[i] * (1.0f - bypassGains[(size_t) i]) + d[i] * bypassGains[(size_t) i];
        }
    }

    void FxSlot::processStep (juce::AudioBuffer<float>& audio, int offset, int count) noexcept DSPCORE_NONBLOCKING
    {
        const auto channels = (size_t) juce::jmin (audio.getNumChannels(), maxChannels);
        auto in = juce::dsp::AudioBlock<float> (audio).getSubsetChannelBlock (0, channels).getSubBlock ((size_t) offset, (size_t) count);

        advanceParams (count);

        const auto fading = typeFade.active();

        for (int i = 0; fading && i < count; ++i)
            typeGains[(size_t) i] = typeFade.next();

        auto dry = juce::dsp::AudioBlock<float> (dryBuffer).getSubsetChannelBlock (0, channels).getSubBlock (0, (size_t) count);
        delayDry (in, dry, count, fading);
        mixer->pushDrySamples (dry);

        auto wet = juce::dsp::AudioBlock<float> (wetBuffer).getSubsetChannelBlock (0, channels).getSubBlock (0, (size_t) count);
        wet.copyFrom (in);

        // A kind with memory (delay, reverb, chorus, phaser) hears its input fade in, so it never keeps a step; a
        // level-dependent kind hears the full input and its output fades (its fresh detector would not hold back
        // the make-up gain, so an input fade would come out as a few-ms onset).
        for (size_t ch = 0; fading && ! fadeOutput && ch < channels; ++ch)
            juce::FloatVectorOperations::multiply (wet.getChannelPointer (ch), typeGains.data(), count);

        current->process (wet);

        for (size_t ch = 0; fading && fadeOutput && ch < channels; ++ch)
            juce::FloatVectorOperations::multiply (wet.getChannelPointer (ch), typeGains.data(), count);
        applyType (wet, in, count, fading);
        mixer->mixWetSamples (wet);
        applyBypass (wet, dry, count);

        if (fading && ! typeFade.active())
            previous = nullptr;

        in.copyFrom (wet);
    }

    void FxSlot::process (juce::AudioBuffer<float>& audio, const juce::MidiBuffer&) noexcept DSPCORE_NONBLOCKING
    {
        if (mixer == nullptr)
            return;

        if (tempoSource != nullptr)
            tempo = tempoSource->currentBpm();   // ruling 2c: synced engines follow the sequencer clock

        const auto total = audio.getNumSamples();

        for (int offset = 0; offset < total;)
        {
            updateControls();
            const auto step = paramsGliding() ? 1 : controlStep;
            const auto count = juce::jmin (step, capacity, total - offset);
            processStep (audio, offset, count);
            offset += count;
        }
    }
}
