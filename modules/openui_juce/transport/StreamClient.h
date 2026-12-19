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
        /** What the client reports, all on the message thread: each run of new program text (hand it to Panel::push), the
            end of a complete reply (Panel::end), or a failure with a message fit to show a person (the key is never in it). */
        struct Events
        {
            std::function<void (const juce::String&)> onText;
            std::function<void()> onDone;
            std::function<void (const juce::String& plain)> onError;
        };

        /** The caller's way to run a function on the message thread later (see the class comment). */
        using Poster = std::function<void (std::function<void()>)>;

        /** `TransportConfig` names the service, model and key (configFromEnvironment reads them). Sends nothing yet. */
        StreamClient (TransportConfig, Events, Poster post);

        /** Cancels the request in flight and joins its thread: no event arrives once it returns. */
        ~StreamClient();

        /** Cancels any request in flight, then starts this one. */
        void send (const juce::String& systemPrompt, const juce::String& userText);

        /** Stops the request in flight; no event follows. */
        void cancel();

        /** True while a request is in flight: from send() until its onDone or onError, or cancel(). */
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
