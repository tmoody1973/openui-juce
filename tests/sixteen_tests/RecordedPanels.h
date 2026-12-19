#pragma once

#include "../../apps/sixteen/Recordings.h"

/** Panels as the recordings in recordings/ leave them, for tests that need the real thing (Task 12c, request 9). */
namespace sixteen::testing
{
    /** The program shown after the bundled recordings are replayed in order, up to and including the one for `lastRequest`:
        the first as a fresh program, each later one merged by statement name as an edit is. Empty if no recording has it. */
    inline juce::String programThrough (const juce::String& lastRequest)
    {
        juce::String program;

        for (const auto& request : bundledRequests())
            if (const auto recording = findRecording (request))
            {
                program = program.isEmpty() ? recording->content : openui::lang::mergeProgram (program, recording->content);

                if (request == lastRequest)
                    return program;
            }

        return {};
    }

    /** The same as a saved panel (SixteenProcessor::setPanelSource, RequestController::restore). */
    inline juce::String savedThrough (const juce::String& lastRequest)
    {
        return openui::transport::writeStoredMessage (programThrough (lastRequest), {}, "sixteen@0.8.0");
    }
}
