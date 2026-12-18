#pragma once

#include <juce_core/juce_core.h>
#include <string>
#include <vector>

namespace openui::transport
{
    /** One server-sent event: the `event:` name (empty when absent) and its `data:` lines joined with `\n`. */
    struct SseEvent
    {
        juce::String event, data;
    };

    /** Splits a byte stream into server-sent events. Bytes are buffered until a line ends, so a read may split a line or a
        multi-byte UTF-8 character anywhere. An event ends at a blank line; lines starting with `:` are comments.
        A GUI-free, single-threaded helper: feed it from one thread. */
    class SseParser
    {
    public:
        /** Appends bytes and returns every event they completed. */
        std::vector<SseEvent> push (const char* bytes, size_t n);

        /** The stream ended: discards an unterminated line and an event without its closing blank line (returns no events), so a
            cut-off stream never yields half an event. */
        std::vector<SseEvent> finish();

    private:
        void line (const std::string& raw, std::vector<SseEvent>& out);

        std::string pending;                    // bytes of the line still being received
        juce::String eventName, dataText;
        bool haveData = false;
    };
}
