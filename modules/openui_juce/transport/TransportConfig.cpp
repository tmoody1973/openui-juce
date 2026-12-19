namespace openui::transport
{
    namespace
    {
        constexpr auto claudeUrl = "https://api.anthropic.com/v1/messages";

        juce::var message (const juce::String& role, const juce::var& content)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("role", role);
            o->setProperty ("content", content);
            return o;
        }
    }

    std::optional<TransportConfig> configFrom (const juce::String& savedKey, const Environment& env, juce::String& whyNot)
    {
        TransportConfig c;
        c.key = env ("SIXTEEN_API_KEY").trim();

        if (c.key.isEmpty())
            c.key = savedKey.trim();

        if (c.key.isEmpty())
        {
            whyNot = "No key set. Click Key to add one.";
            return std::nullopt;
        }

        c.model = env ("SIXTEEN_MODEL").trim();

        if (c.model.isEmpty())
            c.model = "claude-sonnet-5-5";

        const auto endpoint = env ("SIXTEEN_ENDPOINT").trim();
        c.format = endpoint.isEmpty() ? Format::claude : Format::openAi;
        c.endpoint = juce::URL (endpoint.isEmpty() ? juce::String (claudeUrl) : endpoint);
        return c;
    }

    juce::String processEnvironment (const juce::String& name)  { return juce::SystemStats::getEnvironmentVariable (name, {}); }

    std::optional<TransportConfig> configFromEnvironment (juce::String& whyNot)
    {
        return configFrom ({}, processEnvironment, whyNot);
    }

    HttpRequest buildRequest (const TransportConfig& c, const juce::String& systemPrompt, const juce::String& userText)
    {
        auto* body = new juce::DynamicObject();
        juce::var bodyVar (body);
        body->setProperty ("model", c.model);
        body->setProperty ("stream", true);

        HttpRequest r;
        r.headers = "Authorization: Bearer " + c.key + "\r\ncontent-type: application/json";

        if (c.format == Format::claude)
        {
            auto* block = new juce::DynamicObject();
            block->setProperty ("type", "text");
            block->setProperty ("text", systemPrompt);
            auto* cache = new juce::DynamicObject();
            cache->setProperty ("type", "ephemeral");
            block->setProperty ("cache_control", juce::var (cache));

            body->setProperty ("max_tokens", 8192);
            body->setProperty ("system", juce::Array<juce::var> { juce::var (block) });
            body->setProperty ("messages", juce::Array<juce::var> { message ("user", userText) });
            r.url = c.endpoint;
            r.headers << "\r\nanthropic-version: 2026-10-21";
        }
        else
        {
            body->setProperty ("messages", juce::Array<juce::var> { message ("system", systemPrompt), message ("user", userText) });
            r.url = c.endpoint.getChildURL ("chat/completions");
        }

        r.body = juce::JSON::toString (bodyVar, true);
        return r;
    }
}
