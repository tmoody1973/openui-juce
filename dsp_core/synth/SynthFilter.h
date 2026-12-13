#pragma once

namespace dspcore
{
    /** The synth's shared filter and level, its own graph node after SynthDevice (spec 2.1, decision 8):
        dsp::LadderFilter (LPF24, BPF24 or HPF24, drive 1.0) x synth{d}_level. A filter-mode change dips
        the output 5 ms out and 5 ms in, switching the ladder at the silent point (spec 3.2, section 4). */
    class SynthFilter final : public Device
    {
    public:
        static constexpr double dipSeconds = 0.005;
        static constexpr int subBlock = 16;   // cutoff and resonance targets update every 16 samples

        explicit SynthFilter (const SynthRefs& refs);

        void prepare (double sampleRate, int maxBlock) override;
        void reset() noexcept override;
        void process (juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi) noexcept DSPCORE_NONBLOCKING override;

    private:
        using Mode = juce::dsp::LadderFilterMode;

        Mode wantedMode() const noexcept DSPCORE_NONBLOCKING;
        void processSub (juce::AudioBuffer<float>& audio, int from, int count) noexcept DSPCORE_NONBLOCKING;

        SynthRefs refs;
        juce::dsp::LadderFilter<float> ladder;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cutoff, level;   // Hz, linear gain
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> resonance;
        Mode currentMode = Mode::LPF24;
        int dipLength = 240, dipPos = 0;   // dipPos 0 = full level, dipLength = silent
    };
}
