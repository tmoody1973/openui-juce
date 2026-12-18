#pragma once

namespace dspcore
{
    /** Delay (spec 3.3.3): `dsp::DelayLine<float, Lagrange3rd>` holding up to 2 s, an SVF low-pass in the
        feedback path, free or tempo-synced time glided over 50 ms, optional ping-pong. The wet output is the
        delay line's output. All buffers are sized in prepare(). */
    class DelayEngine final : public FxEngine
    {
    public:
        void prepare (const juce::dsp::ProcessSpec&) override;
        void reset() noexcept DSPCORE_NONBLOCKING override;
        void setParams (const std::array<float, numFxParams>& p01, double bpm) noexcept DSPCORE_NONBLOCKING override;
        void process (juce::dsp::AudioBlock<float> block) noexcept DSPCORE_NONBLOCKING override;

    private:
        static constexpr int maxChannels = 2;

        float targetDelaySamples (const std::array<float, numFxParams>& p, double bpm) const noexcept DSPCORE_NONBLOCKING;
        void setDamping (float hz) noexcept DSPCORE_NONBLOCKING;

        juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> line;
        juce::dsp::StateVariableTPTFilter<float> damping;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> delaySamples;
        double fs = 48000.0;
        float feedback = 0.0f, dampingHz = -1.0f;
        int dampingFade = 480;   // both 10 ms fades below, in samples
        int dampingPos = 0;      // the damping filter's share of the loop: 0 (out) ... dampingFade (in)
        int crossPos = 0;        // the crossed echo's share of the feedback (ping-pong): 0 ... dampingFade
        bool dampingOn = false, pingPong = false, fresh = true;   // fresh: the next setParams jumps, no glide
    };
}
