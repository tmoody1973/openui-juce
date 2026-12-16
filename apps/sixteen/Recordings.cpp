#include "Recordings.h"

#ifndef SIXTEEN_HAS_RECORDINGS
 #error "SIXTEEN_HAS_RECORDINGS comes from apps/sixteen/CMakeLists.txt (1 when recordings/ holds .openui.txt files)"
#endif

#if SIXTEEN_HAS_RECORDINGS
 #include <SixteenRecordingsData.h>
#endif

namespace sixteen
{
    std::optional<openui::transport::StoredMessage> findRecordingIn (const juce::StringArray& storedMessages,
                                                                     const juce::String& request)
    {
        const auto wanted = request.trim();

        if (wanted.isEmpty())
            return std::nullopt;

        for (const auto& text : storedMessages)
            if (auto m = openui::transport::parseStoredMessage (text); m.context["request"].toString().trim().equalsIgnoreCase (wanted))
                return m;

        return std::nullopt;
    }

    std::optional<openui::transport::StoredMessage> findRecording (const juce::String& request)
    {
        juce::StringArray all;   // ponytail: parsed on every lookup; a handful of files, one lookup per Build

       #if SIXTEEN_HAS_RECORDINGS
        for (int i = 0; i < SixteenRecordingsData::namedResourceListSize; ++i)
        {
            int size = 0;

            if (const auto* data = SixteenRecordingsData::getNamedResource (SixteenRecordingsData::namedResourceList[i], size))
                all.add (juce::String::fromUTF8 (data, size));
        }
       #endif

        return findRecordingIn (all, request);
    }
}
