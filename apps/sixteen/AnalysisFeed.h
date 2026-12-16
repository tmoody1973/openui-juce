#pragma once

#include <dsp_core/dsp_core.h>
#include <openui_audio/openui_audio.h>

namespace sixteen
{
    /** The nine read-only variables the analysis feed publishes (dsp-spec 3.6), in this order, without the `$`. */
    const juce::StringArray& analysisNames();

    /** Message thread: stores one analysis readout under the names above, as read-only variables (design 6.6).
        `analysisNames()` must have been passed to ParameterBridge::addReadOnly. The bridge stores a value only when it
        changed, so a steady meter or an unchanged `$spectrum` posts nothing. Reads the readout only: draining the
        analysis tap belongs to the processor's timer. */
    void publishAnalysis (openui::audio::ParameterBridge&, const dspcore::AnalysisReadout&);
}
