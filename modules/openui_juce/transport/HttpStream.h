#pragma once

#include <juce_core/juce_core.h>
#include <atomic>
#include <functional>
#include <mutex>

namespace openui::transport
{
    struct HttpRequest
    {
        juce::URL url;
        juce::String headers;   // "Name: value" lines, as juce::WebInputStream::withExtraHeaders takes them
        juce::String body;      // sent as a POST
        int idleTimeoutMs = 20000;   // no bytes for this long ends the request with an error
    };

    /** One streamed HTTP POST on its own thread. Every callback runs on that thread; bytes are delivered as they arrive,
        not when the body ends. The destructor cancels and joins: no callback runs once it returns. After cancel() no new
        callback starts (one already running finishes). GUI-free. */
    class HttpStream final : private juce::Thread
    {
    public:
        struct Callbacks
        {
            std::function<void (int status)> onStatus;
            std::function<void (const char*, size_t)> onBytes;
            std::function<void (juce::String error)> onFailed;   // not called after cancel()
            std::function<void()> onFinished;                    // the body ended; on macOS a dropped connection cannot be told apart from a clean end,
                                                                 // so callers must require the protocol's own terminal event
        };

        HttpStream (HttpRequest, Callbacks);
        ~HttpStream() override;

        void start();
        void cancel();

    private:
        void run() override;

        HttpRequest request;
        Callbacks callbacks;
        std::atomic<bool> cancelled { false };
        std::mutex streamLock;
        juce::WebInputStream* stream = nullptr;   // guarded by streamLock; set while run() owns a stream

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HttpStream)
    };
}
