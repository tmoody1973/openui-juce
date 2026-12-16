namespace openui::transport
{
    std::vector<SseEvent> SseParser::push (const char* bytes, size_t n)
    {
        std::vector<SseEvent> out;

        for (size_t i = 0; i < n; ++i)
        {
            if (bytes[i] != '\n')
            {
                pending.push_back (bytes[i]);
                continue;
            }

            if (! pending.empty() && pending.back() == '\r')   // CRLF
                pending.pop_back();

            line (pending, out);
            pending.clear();
        }

        return out;
    }

    std::vector<SseEvent> SseParser::finish()
    {
        // The stream ended: an unterminated line and an event without its closing blank line are dropped (the WHATWG rule),
        // so a connection cut mid-event never yields half an event.
        pending.clear();
        eventName = {};
        dataText = {};
        haveData = false;
        return {};
    }

    void SseParser::line (const std::string& raw, std::vector<SseEvent>& out)
    {
        if (raw.empty())   // blank line: dispatch
        {
            if (haveData)
                out.push_back ({ eventName, dataText });

            eventName = {};
            dataText = {};
            haveData = false;
            return;
        }

        if (raw.front() == ':')   // comment
            return;

        const auto colon = raw.find (':');
        const auto field = raw.substr (0, colon);
        auto value = colon == std::string::npos ? std::string() : raw.substr (colon + 1);

        if (! value.empty() && value.front() == ' ')   // one leading space is not part of the value
            value.erase (0, 1);

        const auto text = juce::String::fromUTF8 (value.data(), (int) value.size());

        if (field == "data")
        {
            dataText = haveData ? dataText + "\n" + text : text;
            haveData = true;
        }
        else if (field == "event")
        {
            eventName = text;
        }
        // id, retry and unknown fields are ignored.
    }
}
