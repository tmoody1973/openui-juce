#include "AnalysisFeed.h"

namespace sixteen
{
    const juce::StringArray& analysisNames()
    {
        static const juce::StringArray names { "meter_peak_l", "meter_peak_r", "meter_rms_l", "meter_rms_r",
                                               "loudness_momentary", "loudness_shortterm", "loudness_integrated",
                                               "true_peak", "spectrum" };
        return names;
    }

    void publishAnalysis (openui::audio::ParameterBridge& bridge, const dspcore::AnalysisReadout& r)
    {
        bridge.publish ("meter_peak_l", r.peakDb[0]);
        bridge.publish ("meter_peak_r", r.peakDb[1]);
        bridge.publish ("meter_rms_l", r.rmsDb[0]);
        bridge.publish ("meter_rms_r", r.rmsDb[1]);
        bridge.publish ("loudness_momentary", r.momentary);
        bridge.publish ("loudness_shortterm", r.shortTerm);
        bridge.publish ("loudness_integrated", r.integrated);
        bridge.publish ("true_peak", r.truePeakDb);

        juce::Array<juce::var> bands;

        for (const auto band : r.spectrum)
            bands.add ((double) band);

        bridge.publish ("spectrum", bands);   // juce::var's != compares arrays element by element: unchanged posts nothing
    }
}
