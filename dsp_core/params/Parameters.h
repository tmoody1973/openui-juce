#pragma once

namespace dspcore
{
    inline constexpr int numPads = 16, numSynths = 3, numFx = 8, numFxParams = 6;

    struct PadRefs
    {
        juce::AudioParameterFloat *level, *pan, *pitch, *start, *attack, *decay, *cutoff, *resonance;
        juce::AudioParameterBool* mute;
    };

    struct PadsRefs
    {
        juce::AudioParameterFloat* level;
        juce::AudioParameterBool *lofi, *cap;
    };

    struct OscRefs
    {
        juce::AudioParameterChoice* wave;
        juce::AudioParameterInt* octave;
        juce::AudioParameterFloat *detune, *level;
    };

    struct SynthRefs
    {
        std::array<OscRefs, 2> osc;
        juce::AudioParameterFloat *attack, *decay, *sustain, *release, *cutoff, *resonance, *level;
        juce::AudioParameterChoice* filter;
    };

    struct FxRefs
    {
        juce::AudioParameterInt* type;
        std::array<juce::AudioParameterFloat*, numFxParams> p;
        juce::AudioParameterFloat* mix;
        juce::AudioParameterBool* bypass;
        juce::AudioParameterChoice* input;
    };

    struct SeqRefs
    {
        juce::AudioParameterFloat *tempo, *swing;
        juce::AudioParameterInt* length;
        juce::AudioParameterChoice* repeat;
        juce::AudioParameterBool* play;
    };

    struct MasterRefs
    {
        juce::AudioParameterFloat* volume;
        juce::AudioParameterBool* limiter;
    };

    /** Device order and bypass (spec 2.4). Effect bypass lives in FxRefs; master has neither. */
    struct RackRefs
    {
        juce::AudioParameterInt* padsPosition;
        juce::AudioParameterBool* padsBypass;
        std::array<juce::AudioParameterInt*, numSynths> synthPosition;
        std::array<juce::AudioParameterBool*, numSynths> synthBypass;
        std::array<juce::AudioParameterInt*, numFx> fxPosition;
    };

    /** Typed pointers into the parameters addParameters() created. The parameters are owned
        by whoever receives the vector (the processor's AudioProcessorValueTreeState). */
    struct ParamRefs
    {
        std::array<PadRefs, numPads> pad;
        PadsRefs pads;
        std::array<SynthRefs, numSynths> synth;
        std::array<FxRefs, numFx> fx;
        SeqRefs seq;
        MasterRefs master;
        RackRefs rack;
    };

    /** Appends all 298 parameters (pads, synths, fx, seq, master, rack, in that order) and
        returns typed pointers to them. Message thread, called once while building the layout. */
    ParamRefs addParameters (std::vector<std::unique_ptr<juce::RangedAudioParameter>>& out);
}
