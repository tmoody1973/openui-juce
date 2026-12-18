#pragma once

#include <juce_core/juce_core.h>

#include <functional>

namespace sixteen
{
    /** The outcome of one `load_sample`, as the host measured it. `seconds` is the file's length; `remainingSeconds` is
        always max (0, 26 - used) after the attempt, whatever the reason for a refusal (design S3). */
    struct SampleLoad
    {
        bool ok = false;
        juce::String reason;
        double seconds = 0.0, neededSeconds = 0.0, remainingSeconds = 0.0;
    };

    /** What the `load_sample` tool needs from the host, so the tool never depends on dsp_core. `load` runs the decode off the
        message thread and calls `done` on the message thread; `pad` is 1 to 16 and `name` a library sample name.
        `secondsLeft` is max (0, 26 - used) now. Both are optional: a null host refuses every load. */
    struct SampleHost
    {
        std::function<void (int pad, const juce::String& name, std::function<void (SampleLoad)> done)> load;
        std::function<double()> secondsLeft;
    };
}
