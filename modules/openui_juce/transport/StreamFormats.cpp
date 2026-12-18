namespace openui::transport
{
    namespace
    {
        StreamDelta make (StreamDelta::Kind k, juce::String t = {})  { return { k, std::move (t) }; }

        juce::String errorMessage (const juce::var& error)
        {
            const auto m = error.getProperty ("message", {}).toString();
            return m.isNotEmpty() ? m : juce::String ("unknown error");
        }
    }

    StreamDelta readClaudeEvent (const SseEvent& e)
    {
        const auto v = juce::JSON::parse (e.data);
        const auto type = v.getProperty ("type", {}).toString();

        if (type == "message_stop")
            return make (StreamDelta::Kind::end);

        if (type == "error")
            return make (StreamDelta::Kind::error, errorMessage (v.getProperty ("error", {})));

        if (type == "content_block_delta")
        {
            const auto delta = v.getProperty ("delta", {});

            if (delta.getProperty ("type", {}).toString() == "text_delta")
                return make (StreamDelta::Kind::text, delta.getProperty ("text", {}).toString());
        }

        return make (StreamDelta::Kind::ignore);
    }

    StreamDelta readOpenAiEvent (const SseEvent& e)
    {
        if (e.data.trim() == "[DONE]")
            return make (StreamDelta::Kind::end);

        const auto v = juce::JSON::parse (e.data);

        if (v.hasProperty ("error"))
            return make (StreamDelta::Kind::error, errorMessage (v.getProperty ("error", {})));

        if (auto* choices = v.getProperty ("choices", {}).getArray(); choices != nullptr && ! choices->isEmpty())
        {
            const auto text = (*choices)[0].getProperty ("delta", {}).getProperty ("content", {}).toString();

            if (text.isNotEmpty())
                return make (StreamDelta::Kind::text, text);
        }

        return make (StreamDelta::Kind::ignore);
    }
}
