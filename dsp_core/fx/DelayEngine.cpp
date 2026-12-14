namespace dspcore
{
    namespace
    {
        constexpr double delayMaxSeconds = 2.0, delayGlideSeconds = 0.050;     // spec 3.3.3
        constexpr float delayBeats[] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f };    // free, 1/16, 1/8, dotted 1/8, 1/4
        constexpr float delayDampingOffHz = 20000.0f;                          // p3 at 20 kHz = filter off
        constexpr double delayDampingFadeSeconds = 0.010;                      // filter in / out, ping-pong on / off
    }

    void DelayEngine::prepare (const juce::dsp::ProcessSpec& spec)
    {
        fs = spec.sampleRate;
        // Sets the buffer length, then prepare() sizes it per channel (juce_DelayLine.cpp:93-99, :77-90).
        line.setMaximumDelayInSamples ((int) std::ceil (delayMaxSeconds * fs) + 4);
        line.prepare (spec);
        damping.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        damping.prepare (spec);
        delaySamples.reset (fs, delayGlideSeconds);
        dampingFade = juce::jmax (1, (int) std::lround (delayDampingFadeSeconds * fs));
        dampingHz = -1.0f;
        fresh = true;
    }

    void DelayEngine::reset() noexcept DSPCORE_NONBLOCKING
    {
        line.reset();      // fills, no allocation (juce_DelayLine.cpp:102-110)
        damping.reset();
        fresh = true;   // the next setParams also puts the filter fully in or out (dampingPos)
    }

    /** Synced time = (60 / BPM) x beats (spec 3.3.3); free time is p1, 1 ... 2000 ms, log. */
    float DelayEngine::targetDelaySamples (const std::array<float, numFxParams>& p, double bpm) const noexcept DSPCORE_NONBLOCKING
    {
        const auto step = fxmap::steps5 (p[3]);
        const auto seconds = step == 0 ? (double) fxmap::logarithmic (p[0], 1.0f, 2000.0f) / 1000.0
                                       : 60.0 / juce::jmax (1.0, bpm) * (double) delayBeats[step];
        return (float) juce::jlimit (2.0, delayMaxSeconds * fs, seconds * fs);
    }

    /** Off (20 kHz), the filter keeps running at 20 kHz and is faded out of the loop over 10 ms (raised cosine),
        and faded back in when it comes on: its state and cutoff follow the signal all along, so neither switch
        is a step (a step in the loop repeats every echo). */
    void DelayEngine::setDamping (float hz) noexcept DSPCORE_NONBLOCKING
    {
        dampingOn = hz < delayDampingOffHz;
        const auto cutoff = juce::jmin (hz, (float) (0.49 * fs));   // must stay below fs/2 (juce_StateVariableTPTFilter.cpp:54)

        if (! juce::exactlyEqual (cutoff, dampingHz))
        {
            damping.setCutoffFrequency (cutoff);
            dampingHz = cutoff;
        }
    }

    void DelayEngine::setParams (const std::array<float, numFxParams>& p, double bpm) noexcept DSPCORE_NONBLOCKING
    {
        const auto target = targetDelaySamples (p, bpm);

        if (fresh)
            delaySamples.setCurrentAndTargetValue (target);
        else
            delaySamples.setTargetValue (target);

        feedback = fxmap::linear (p[1], 0.0f, 0.95f);
        setDamping (fxmap::logarithmic (p[2], 1000.0f, delayDampingOffHz));

        if (fresh)
        {
            dampingPos = dampingOn ? dampingFade : 0;
            crossPos = p[4] >= 0.5f ? dampingFade : 0;
        }

        fresh = false;
        pingPong = p[4] >= 0.5f;   // p6 unused
    }

    /** Per sample: read y[n] = w[n - D] before writing w[n] = x[n] + feedback * lowpass(y), so the k-th echo
        lands at exactly k x D. Reading before the write is safe while D >= 2: the read and write pointers
        move together, one step per sample (juce_DelayLine.cpp:114-132), and the Lagrange read starts one
        sample nearer than D (juce_DelayLine.h:291-297). Ping-pong feeds each channel's echo to the other;
        switching it crossfades the feedback between the channel's own echo and the other's over 10 ms (raised
        cosine, spec Amendment 12), so the loop has no step. */
    void DelayEngine::process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING
    {
        const auto channels = (int) juce::jmin (block.getNumChannels(), (size_t) maxChannels);
        const auto stereo = channels == 2;

        for (size_t i = 0; i < block.getNumSamples(); ++i)
        {
            const auto d = delaySamples.getNextValue();
            dampingPos += dampingOn ? (dampingPos < dampingFade ? 1 : 0) : (dampingPos > 0 ? -1 : 0);
            const auto share = raisedCosine ((float) dampingPos / (float) dampingFade);
            crossPos += pingPong ? (crossPos < dampingFade ? 1 : 0) : (crossPos > 0 ? -1 : 0);
            const auto crossShare = stereo ? raisedCosine ((float) crossPos / (float) dampingFade) : 0.0f;
            std::array<float, maxChannels> y {};

            for (int ch = 0; ch < channels; ++ch)
                y[(size_t) ch] = line.popSample (ch, d);

            for (int ch = 0; ch < channels; ++ch)
            {
                auto* s = block.getChannelPointer ((size_t) ch);
                const auto own = y[(size_t) ch];
                const auto back = own + (y[(size_t) (stereo ? 1 - ch : ch)] - own) * crossShare;
                const auto damped = damping.processSample (ch, back);   // runs even when off (setDamping)

                line.pushSample (ch, s[i] + feedback * (back + (damped - back) * share));
                s[i] = y[(size_t) ch];
            }
        }
    }
}
