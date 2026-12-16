#pragma once

#include "HttpStream.h"
#include "StreamFormats.h"
#include <optional>

namespace openui::transport
{
    /** Where and how to ask for a reply. `key` is a secret: it only ever goes into a request header. */
    struct TransportConfig
    {
        Format format = Format::claude;
        juce::URL endpoint;
        juce::String model, key;
    };

    /** Reads SIXTEEN_API_KEY, SIXTEEN_MODEL (default claude-sonnet-5-5) and SIXTEEN_ENDPOINT (set: OpenAI-style at that base URL;
        unset: Anthropic). Without a key returns nothing and sets `whyNot`. */
    std::optional<TransportConfig> configFromEnvironment (juce::String& whyNot);

    /** The POST for one request: system prompt plus one user message, streamed. */
    HttpRequest buildRequest (const TransportConfig&, const juce::String& systemPrompt, const juce::String& userText);
}
