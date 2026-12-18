#include "AnalysisFeed.h"

#include <cmath>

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
        juce::Array<juce::var> bands;

        for (const auto band : r.spectrum)
            bands.add ((double) band);

        // One batch, one evaluation (final review I1). juce::var's != compares arrays element by element: an unchanged
        // $spectrum posts nothing.
        bridge.publish ({ { "meter_peak_l", r.peakDb[0] },
                          { "meter_peak_r", r.peakDb[1] },
                          { "meter_rms_l", r.rmsDb[0] },
                          { "meter_rms_r", r.rmsDb[1] },
                          { "loudness_momentary", r.momentary },
                          { "loudness_shortterm", r.shortTerm },
                          { "loudness_integrated", r.integrated },
                          { "true_peak", r.truePeakDb },
                          { "spectrum", bands } });
    }

    const juce::StringArray& sampleSecondsNames()
    {
        static const juce::StringArray names { "pads_seconds_used", "pads_seconds_left" };
        return names;
    }

    void publishSampleSeconds (openui::audio::ParameterBridge& bridge, double usedSeconds)
    {
        const auto tenth = [] (double seconds) { return std::round (seconds * 10.0) / 10.0; };
        bridge.publish ({ { "pads_seconds_used", tenth (usedSeconds) },
                          { "pads_seconds_left", tenth (juce::jmax (0.0, dspcore::SampleStore::capSeconds - usedSeconds)) } });
    }
}
