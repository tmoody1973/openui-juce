#pragma once

namespace dspcore::ids
{
    // IDs are 1-based: pad (3, "cutoff") is "pad3_cutoff"; fx (5, "mix") is "fx5_mix".
    inline juce::String pad (int n, const char* suffix)   { return "pad" + juce::String (n) + "_" + suffix; }
    inline juce::String synth (int d, const char* suffix) { return "synth" + juce::String (d) + "_" + suffix; }
    inline juce::String fx (int n, const char* suffix)    { return "fx" + juce::String (n) + "_" + suffix; }

    inline juce::String synthOsc (int d, int o, const char* suffix)
    {
        return "synth" + juce::String (d) + "_osc" + juce::String (o) + "_" + suffix;
    }
}
