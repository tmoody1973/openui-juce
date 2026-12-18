#pragma once

namespace dspcore
{
    /** One effect type's signal path, owned by an FxSlot (spec 3.3). The slot does the dry/wet mix,
        the bypass, the type crossfade and the smoothing of the six values; an engine only maps the
        smoothed 0..1 values onto its own units and processes audio.

        prepare() allocates and runs on the message thread. reset(), setParams() and process() run on the
        audio thread and never allocate, lock or log. */
    class FxEngine
    {
    public:
        virtual ~FxEngine() = default;

        virtual void prepare (const juce::dsp::ProcessSpec&) = 0;
        virtual void reset() noexcept DSPCORE_NONBLOCKING = 0;

        /** The slot's six smoothed values, normalised 0..1, and the tempo. Called every sample while any value glides,
            every 32 samples when all are still (spec Amendment 11). */
        virtual void setParams (const std::array<float, numFxParams>& p01, double bpm) noexcept DSPCORE_NONBLOCKING = 0;

        /** In place. The wet signal only; the slot mixes the dry back in. */
        virtual void process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING = 0;

        /** Samples of delay this engine adds. Fixed once prepare() has run. */
        virtual int latencySamples() const noexcept DSPCORE_NONBLOCKING { return 0; }
    };
}
