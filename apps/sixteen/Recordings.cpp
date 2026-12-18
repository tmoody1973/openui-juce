#include "Recordings.h"

#include <algorithm>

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

    namespace
    {
        /** The embedded recordings' text, in file-name order (the resource list's own order is not promised). */
        juce::StringArray embeddedRecordings()
        {
            std::vector<std::pair<juce::String, juce::String>> files;   // ponytail: parsed per call; a handful of files

           #if SIXTEEN_HAS_RECORDINGS
            for (int i = 0; i < SixteenRecordingsData::namedResourceListSize; ++i)
            {
                int size = 0;
                const auto* name = SixteenRecordingsData::namedResourceList[i];

                if (const auto* data = SixteenRecordingsData::getNamedResource (name, size))
                    files.emplace_back (SixteenRecordingsData::getNamedResourceOriginalFilename (name), juce::String::fromUTF8 (data, size));
            }
           #endif

            std::sort (files.begin(), files.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });

            juce::StringArray all;

            for (const auto& f : files)
                all.add (f.second);

            return all;
        }
    }

    std::optional<openui::transport::StoredMessage> findRecording (const juce::String& request)
    {
        return findRecordingIn (embeddedRecordings(), request);
    }

    std::vector<juce::String> bundledRequestsIn (const juce::StringArray& storedMessages)
    {
        std::vector<juce::String> requests;

        for (const auto& text : storedMessages)
            if (const auto request = openui::transport::parseStoredMessage (text).context["request"].toString().trim(); request.isNotEmpty())
                requests.push_back (request);

        return requests;
    }

    std::vector<juce::String> bundledRequests()  { return bundledRequestsIn (embeddedRecordings()); }
}
