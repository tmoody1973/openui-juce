#pragma once

#include <openui_juce/openui_juce.h>

#include <optional>

namespace sixteen
{
    /** The first stored message in `storedMessages` whose `context.request` matches `request`, both trimmed, case ignored. */
    std::optional<openui::transport::StoredMessage> findRecordingIn (const juce::StringArray& storedMessages,
                                                                     const juce::String& request);

    /** The same over the recordings embedded from the repo's recordings folder (every .openui.txt in it); finds nothing
        in a tree whose recordings folder is empty. */
    std::optional<openui::transport::StoredMessage> findRecording (const juce::String& request);
}
