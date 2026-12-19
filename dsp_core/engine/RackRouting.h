#pragma once

namespace dspcore::rack
{
    // fx{n}_input's choice index is the routing token (Parameters.cpp, paramFxInputChoices): 0 Auto, 1 Pads,
    // 2-4 Synth 1-3, 5-7 their pre-filter taps, 8-15 Fx 1-8, 16 Input.
    constexpr int tokenAuto = 0, tokenPads = 1, tokenSynth = 2, tokenPreFilter = 5, tokenFx = 8, tokenInput = 16,
                  numTokens = 17;

    constexpr bool isFx (DeviceId id) noexcept     { return (int) id >= (int) DeviceId::fx1 && (int) id <= (int) DeviceId::fx8; }
    constexpr bool isSynth (DeviceId id) noexcept  { return (int) id >= (int) DeviceId::synth1 && (int) id <= (int) DeviceId::synth3; }
    constexpr int fxIndex (DeviceId id) noexcept    { return (int) id - (int) DeviceId::fx1; }
    constexpr int synthIndex (DeviceId id) noexcept { return (int) id - (int) DeviceId::synth1; }

    constexpr int tokenOf (DeviceId id) noexcept
    {
        if (id == DeviceId::pads)  return tokenPads;
        if (id == DeviceId::input) return tokenInput;
        return isSynth (id) ? tokenSynth + synthIndex (id) : tokenFx + fxIndex (id);
    }

    constexpr DeviceId deviceOfToken (int token) noexcept
    {
        if (token == tokenPads)       return DeviceId::pads;
        if (token == tokenInput)      return DeviceId::input;
        if (token < tokenPreFilter)   return synthId (token - tokenSynth);
        if (token < tokenFx)          return synthId (token - tokenPreFilter);
        return fxId (token - tokenFx);
    }

    /** Which output each effect takes. `takenBy[token]` is the effect taking that output (-1 none); `takes[fx]` is an
        effect's accepted token (0 none); `source[fx]` names it; `silence[fx]` is the diagnostic when it gets silence. */
    struct Inputs
    {
        std::array<int, numTokens> takenBy;
        std::array<int, numFx> takes {};
        std::array<juce::String, numFx> source, silence;
        juce::StringArray diagnostics;   // the silence lines in rack order
    };

    /** Spec 2.4 with Amendment 16: named inputs first, then Auto ones, each in rack order. `order` is the wired devices
        top to bottom (no master); `choiceOf (fx)` is fx{n}_input's index; `names` are its choice names. Pure. */
    Inputs resolveInputs (const std::vector<DeviceId>& order, const std::array<bool, numDeviceIds>& wired,
                          const std::function<int (int)>& choiceOf, const juce::StringArray& names);
}
