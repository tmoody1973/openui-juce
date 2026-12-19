#pragma once

#include "HttpStream.h"
#include "StreamFormats.h"
#include <functional>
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

    /** A variable's value by name, empty when unset: the process environment, or a stand-in in tests. */
    using Environment = std::function<juce::String (const juce::String& name)>;

    /** Builds the config from `env`: SIXTEEN_API_KEY (unset: `savedKey`, so the environment's key wins), SIXTEEN_MODEL (default
        claude-sonnet-5-5) and SIXTEEN_ENDPOINT (set: OpenAI-style at that base URL; unset: Anthropic). Without any key returns
        nothing and sets `whyNot`. */
    std::optional<TransportConfig> configFrom (const juce::String& savedKey, const Environment& env, juce::String& whyNot);

    /** The process environment, read through juce::SystemStats. */
    juce::String processEnvironment (const juce::String& name);

    /** configFrom with no saved key, over the process environment. */
    std::optional<TransportConfig> configFromEnvironment (juce::String& whyNot);

    /** The POST for one request: system prompt plus one user message, streamed. */
    HttpRequest buildRequest (const TransportConfig&, const juce::String& systemPrompt, const juce::String& userText);
}
