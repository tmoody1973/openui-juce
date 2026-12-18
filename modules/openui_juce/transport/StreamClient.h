#pragma once

#include "TransportConfig.h"
#include <memory>

namespace openui::transport
{
    /** One reply at a time, streamed from Claude or an OpenAI-style service. Everything public runs on the message thread, and so
        do all `Events`: the network thread only parses and hands text over through `post`. A request has a generation number; a
        hand-over whose generation is stale, or whose client is gone, does nothing. GUI-free: the caller supplies `post`
        (in Sixteen, `[] (auto f) { juce::MessageManager::callAsync (std::move (f)); }`). */
    class StreamClient
    {
    public:
        struct Events
        {
            std::function<void (const juce::String&)> onText;
            std::function<void()> onDone;
            std::function<void (const juce::String& plain)> onError;
        };

        using Poster = std::function<void (std::function<void()>)>;

        StreamClient (TransportConfig, Events, Poster post);
        ~StreamClient();

        /** Cancels any request in flight, then starts this one. */
        void send (const juce::String& systemPrompt, const juce::String& userText);

        /** Stops the request in flight; no event follows. */
        void cancel();

        bool isBusy() const;

    private:
        struct Shared;   // what a hand-over may still touch after this client is gone
        struct Request;

        TransportConfig config;
        std::shared_ptr<Shared> shared;
        std::unique_ptr<HttpStream> stream;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StreamClient)
    };
}
