#pragma once

#include <openui_juce/openui_juce.h>

#include <optional>
#include <vector>

namespace sixteen
{
    /** The first stored message in `storedMessages` whose `context.request` matches `request`, both trimmed, case ignored. */
    std::optional<openui::transport::StoredMessage> findRecordingIn (const juce::StringArray& storedMessages,
                                                                     const juce::String& request);

    /** The same over the recordings embedded from the repo's recordings folder (every .openui.txt in it); finds nothing
        in a tree whose recordings folder is empty. */
    std::optional<openui::transport::StoredMessage> findRecording (const juce::String& request);

    /** The request of each stored message in `storedMessages`, in the order given; one without a request is skipped. */
    std::vector<juce::String> bundledRequestsIn (const juce::StringArray& storedMessages);

    /** The request of every embedded recording, in file-name order: what Replay answers, word for word. The empty panel
        offers each as a suggestion. */
    std::vector<juce::String> bundledRequests();
}
