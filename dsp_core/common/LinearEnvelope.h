#pragma once

namespace dspcore
{
    /** Linear attack / decay / sustain / release envelope (spec amendment 3), shared by pads and synths.

        Every segment is a straight line of exactly round(t x fs) samples. The level is computed from an
        integer sample counter each time (never accumulated), so lengths are exact at any rate. Times are
        read at noteOn / noteOff and not changed during playback.
          attack  0 -> 1       : sample k (0-based) is (k + 1) / N, so the last attack sample is exactly 1
          decay   1 -> sustain : sample k is 1 - (1 - S) (k + 1) / D, ending exactly at S
          sustain holds S
          release L -> 0       : from the level when noteOff arrived, over round(release x fs) samples
        A zero-length segment is skipped. No allocation, no locks. */
    class LinearEnvelope
    {
    public:
        enum class Stage { idle, attack, decay, sustain, release };

        void prepare (double sampleRate) noexcept { fs = sampleRate; reset(); }

        void reset() noexcept DSPCORE_NONBLOCKING
        {
            stage = Stage::idle;
            level = 0.0f;
            counter = length = 0;
        }

        void noteOn (double attackSeconds, double decaySeconds, float sustainLevel) noexcept DSPCORE_NONBLOCKING
        {
            sustain = juce::jlimit (0.0f, 1.0f, sustainLevel);
            attackLength = samplesFor (attackSeconds);
            decayLength = sustain >= 1.0f ? 0 : samplesFor (decaySeconds);   // decay to sustain 1 is no decay
            level = 0.0f;

            if (attackLength > 0)
                enter (Stage::attack, attackLength);
            else
                startDecay();
        }

        void noteOff (double releaseSeconds) noexcept DSPCORE_NONBLOCKING
        {
            if (stage == Stage::idle || stage == Stage::release)
                return;

            const auto n = samplesFor (releaseSeconds);

            if (n <= 0)
            {
                reset();
                return;
            }

            releaseFrom = level;
            enter (Stage::release, n);
        }

        /** The next envelope value. */
        float next() noexcept DSPCORE_NONBLOCKING
        {
            switch (stage)
            {
                case Stage::idle:    return 0.0f;
                case Stage::sustain: return level = sustain;
                case Stage::attack:
                    level = fraction();
                    if (++counter >= length) startDecay();
                    return level;
                case Stage::decay:
                    level = 1.0f - (1.0f - sustain) * fraction();
                    if (++counter >= length) { level = sustain; stage = Stage::sustain; }
                    return level;
                case Stage::release:
                    level = releaseFrom * (1.0f - fraction());
                    if (++counter >= length) { const auto last = level; reset(); return last; }
                    return level;
            }

            return 0.0f;
        }

        bool active() const noexcept { return stage != Stage::idle; }
        bool releasing() const noexcept { return stage == Stage::release; }
        Stage getStage() const noexcept { return stage; }

        /** round (seconds x fs), never negative. */
        int samplesFor (double seconds) const noexcept DSPCORE_NONBLOCKING
        {
            return seconds > 0.0 ? (int) std::llround (seconds * fs) : 0;
        }

    private:
        void enter (Stage s, int n) noexcept DSPCORE_NONBLOCKING { stage = s; counter = 0; length = n; }

        void startDecay() noexcept DSPCORE_NONBLOCKING
        {
            if (decayLength > 0)
                enter (Stage::decay, decayLength);
            else
            {
                stage = Stage::sustain;
                level = sustain;
            }
        }

        /** (k + 1) / N for the current segment, in double so no step is ever lost. */
        float fraction() const noexcept DSPCORE_NONBLOCKING
        {
            return (float) ((double) (counter + 1) / (double) length);
        }

        double fs = 48000.0;
        Stage stage = Stage::idle;
        float level = 0.0f, sustain = 1.0f, releaseFrom = 0.0f;
        int counter = 0, length = 0, attackLength = 0, decayLength = 0;
    };
}
