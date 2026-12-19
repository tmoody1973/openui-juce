#pragma once

#include <juce_core/juce_core.h>

#include <algorithm>
#include <cctype>
#include <atomic>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

// Test-only HTTP server on 127.0.0.1 (ephemeral port). It reads one request, answers with a close-delimited body, and plays
// a script: each entry waits delayMs, then writes its bytes (an empty entry only waits, so it can hold the connection open).
// It serves one connection at a time and closes after the script. The destructor stops and joins it.
class LoopbackServer final : private juce::Thread
{
public:
    using Script = std::vector<std::pair<int, std::string>>;

    explicit LoopbackServer (Script s, int statusCode = 200)
        : juce::Thread ("loopback server"), script (std::move (s)), status (statusCode)
    {
        listener.createListener (0, "127.0.0.1");
        startThread();
    }

    ~LoopbackServer() override
    {
        signalThreadShouldExit();
        stopThread (5000);
    }

    int port() const  { return listener.getBoundPort(); }

    std::string lastRequest() const
    {
        const juce::ScopedLock lock (requestLock);
        return request;
    }

private:
    void run() override
    {
        while (! threadShouldExit())
        {
            if (listener.waitUntilReady (true, 50) <= 0)
                continue;

            std::unique_ptr<juce::StreamingSocket> peer (listener.waitForNextConnection());

            if (peer != nullptr)
                serve (*peer);
        }
    }

    void serve (juce::StreamingSocket& peer)
    {
        // Read the head, then Content-Length more bytes of body.
        std::string received;
        char buf[1024];
        size_t headEnd = std::string::npos;

        while (headEnd == std::string::npos && ! threadShouldExit())
        {
            if (peer.waitUntilReady (true, 50) <= 0)
                continue;

            const auto n = peer.read (buf, sizeof (buf), false);

            if (n <= 0)
                return;

            received.append (buf, (size_t) n);
            headEnd = received.find ("\r\n\r\n");
        }

        if (headEnd == std::string::npos)
            return;

        // Header names are case-insensitive (RFC 9110), so match Content-Length in any case.
        size_t length = 0;
        auto lowerHead = received.substr (0, headEnd);
        std::transform (lowerHead.begin(), lowerHead.end(), lowerHead.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
        const auto at = lowerHead.find ("content-length:");

        if (at != std::string::npos)
            length = (size_t) std::atoi (lowerHead.c_str() + at + 15);

        while (received.size() < headEnd + 4 + length && ! threadShouldExit())
        {
            if (peer.waitUntilReady (true, 50) <= 0)
                continue;

            const auto n = peer.read (buf, sizeof (buf), false);

            if (n <= 0)
                break;

            received.append (buf, (size_t) n);
        }

        {
            const juce::ScopedLock lock (requestLock);
            request = received;
        }

        const auto head = "HTTP/1.1 " + std::to_string (status) + " X\r\nContent-Type: text/event-stream\r\nConnection: close\r\n\r\n";
        peer.write (head.data(), (int) head.size());

        for (const auto& [delayMs, bytes] : script)
        {
            for (int waited = 0; waited < delayMs && ! threadShouldExit(); waited += 10)
                juce::Thread::sleep (10);

            if (threadShouldExit() || (! bytes.empty() && peer.write (bytes.data(), (int) bytes.size()) < 0))
                return;
        }

        // Drain anything the client sent past Content-Length (WinINet adds a CRLF after a POST body). On Windows,
        // closesocket with unread bytes resets the connection, and the client loses the reply's tail and its status.
        for (int waited = 0; waited < 100; waited += 10)
        {
            const auto ready = peer.waitUntilReady (true, 10);

            if (ready < 0 || (ready > 0 && peer.read (buf, sizeof (buf), false) <= 0))
                break;
        }
    }

    juce::StreamingSocket listener;
    const Script script;
    const int status;
    mutable juce::CriticalSection requestLock;
    std::string request;
};
