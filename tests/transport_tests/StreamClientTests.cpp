#include "LoopbackServer.h"
#include "StreamFixtures.h"
#include <deque>
#include <mutex>

using namespace openui::transport;

namespace
{
    // Stands in for the message thread: hand-overs queue here and the test thread runs them in order.
    struct Pump
    {
        std::mutex lock;
        std::deque<std::function<void()>> queue;

        StreamClient::Poster poster()
        {
            return [this] (std::function<void()> f) { const std::scoped_lock l (lock); queue.push_back (std::move (f)); };
        }

        size_t size()  { const std::scoped_lock l (lock); return queue.size(); }

        void runOne()
        {
            std::function<void()> f;
            {
                const std::scoped_lock l (lock);

                if (queue.empty())
                    return;

                f = std::move (queue.front());
                queue.pop_front();
            }
            f();
        }

        void run (const std::function<bool()>& until, int timeoutMs)
        {
            const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;

            while (juce::Time::getMillisecondCounter() < end && ! (until && until()))
            {
                std::function<void()> f;
                {
                    const std::scoped_lock l (lock);

                    if (! queue.empty())
                    {
                        f = std::move (queue.front());
                        queue.pop_front();
                    }
                }

                if (f)
                    f();
                else
                    juce::Thread::sleep (2);
            }
        }
    };

    // The fixture, one event per write, so text arrives piece by piece.
    LoopbackServer::Script playing (const char* name)
    {
        LoopbackServer::Script s;
        const auto all = streamfixtures::load (name);
        size_t from = 0;

        for (auto at = all.find ("\n\n"); at != std::string::npos; at = all.find ("\n\n", from))
        {
            s.push_back ({ 5, all.substr (from, at + 2 - from) });
            from = at + 2;
        }

        return s;
    }

    TransportConfig configFor (const LoopbackServer& server, Format f = Format::claude)
    {
        TransportConfig c;
        c.format = f;
        c.endpoint = juce::URL ("http://127.0.0.1:" + juce::String (server.port()) + "/v1");
        c.model = "m";
        c.key = "test-key";
        return c;
    }

    struct Seen
    {
        juce::StringArray pieces, errors;
        int done = 0;

        StreamClient::Events events()
        {
            return { [this] (const juce::String& t) { pieces.add (t); },
                     [this] { ++done; },
                     [this] (const juce::String& e) { errors.add (e); } };
        }

        juce::String text() const  { return pieces.joinIntoString (""); }
    };

    struct CaptureLogger final : juce::Logger
    {
        juce::StringArray lines;
        void logMessage (const juce::String& m) override  { lines.add (m); }
    };
}

class StreamClientTests final : public juce::UnitTest
{
public:
    StreamClientTests() : juce::UnitTest ("Stream client", "transport") {}

    void runTest() override
    {
        beginTest ("client streams text in order");
        {
            LoopbackServer server (playing ("claude-ok.sse"));
            Pump pump;
            Seen seen;
            auto c = configFor (server, Format::claude);
            StreamClient client (c, seen.events(), pump.poster());
            client.send ("SYS", "hello");
            expect (client.isBusy());
            pump.run ([&] { return seen.done > 0 || ! seen.errors.isEmpty(); }, 8000);

            expectEquals (seen.text(), streamfixtures::program);
            expect (seen.pieces.size() == 3, "one piece per delta: " + juce::String (seen.pieces.size()));
            expectEquals (seen.done, 1);
            expect (seen.errors.isEmpty());
            expect (! client.isBusy());
            expect (juce::String (server.lastRequest()).contains ("\"stream\": true") || juce::String (server.lastRequest()).contains ("\"stream\":true"));
        }

        beginTest ("openai format streams too");
        {
            LoopbackServer server (playing ("openai-ok.sse"));
            Pump pump;
            Seen seen;
            StreamClient client (configFor (server, Format::openAi), seen.events(), pump.poster());
            client.send ("SYS", "hello");
            pump.run ([&] { return seen.done > 0 || ! seen.errors.isEmpty(); }, 8000);
            expectEquals (seen.text(), streamfixtures::program);
            expectEquals (seen.done, 1);
            expect (juce::String (server.lastRequest()).contains ("POST /v1/chat/completions"));
        }

        beginTest ("stream ended early");
        {
            LoopbackServer server (playing ("claude-cut.sse"));
            Pump pump;
            Seen seen;
            StreamClient client (configFor (server), seen.events(), pump.poster());
            client.send ("SYS", "hello");
            pump.run ([&] { return seen.done > 0 || ! seen.errors.isEmpty(); }, 8000);

            expectEquals (seen.text(), juce::String ("root = Stack([t])\nt = Text(\"Sixteen "));
            expectEquals (seen.errors.joinIntoString ("|"), juce::String ("The answer stopped early. Showing what arrived."));
            expectEquals (seen.done, 0);
        }

        beginTest ("error event");
        {
            LoopbackServer server (playing ("claude-error.sse"));
            Pump pump;
            Seen seen;
            StreamClient client (configFor (server), seen.events(), pump.poster());
            client.send ("SYS", "hello");
            pump.run ([&] { return ! seen.errors.isEmpty(); }, 8000);
            pump.run ({}, 100);
            expectEquals (seen.errors.joinIntoString ("|"), juce::String ("Claude stopped: Overloaded"));
            expectEquals (seen.done, 0);
        }

        beginTest ("http errors read plainly");
        {
            const std::vector<std::tuple<int, std::string, juce::String>> cases {
                { 401, "{\"error\":{\"message\":\"bad key\"}}", "Claude refused the key (401)." },
                { 403, "", "Claude refused the key (403)." },
                { 429, "{\"error\":{\"message\":\"slow down\"}}", "Claude answered 429: slow down" },
                { 500, "oops", "Claude answered 500: Internal Server Error" } };

            for (const auto& [status, body, expected] : cases)
            {
                LoopbackServer server ({ { 0, body } }, status);
                Pump pump;
                Seen seen;
                StreamClient client (configFor (server), seen.events(), pump.poster());
                client.send ("SYS", "hello");
                pump.run ([&] { return ! seen.errors.isEmpty(); }, 8000);
                expectEquals (seen.errors.joinIntoString ("|"), expected);
                expect (seen.pieces.isEmpty() && seen.done == 0);
            }
        }

        beginTest ("key never leaves the request");
        {
            CaptureLogger logger;
            juce::Logger::setCurrentLogger (&logger);
            juce::StringArray everything;

            {   // nothing listens on this port
                juce::StreamingSocket probe;
                probe.createListener (0, "127.0.0.1");
                auto c = configFor (*std::make_unique<LoopbackServer> (LoopbackServer::Script{}));
                c.endpoint = juce::URL ("http://127.0.0.1:" + juce::String (probe.getBoundPort()) + "/v1");
                probe.close();

                Pump pump;
                Seen seen;
                StreamClient client (c, seen.events(), pump.poster());
                client.send ("SYS", "hello");
                pump.run ([&] { return ! seen.errors.isEmpty(); }, 15000);
                everything.addArray (seen.errors);
                expectEquals (seen.errors.joinIntoString ("|"), juce::String ("Can't reach Claude. Check the connection."));
            }

            {   // a refusing server that echoes the key back in its body
                LoopbackServer server ({ { 0, "{\"error\":{\"message\":\"key test-key rejected\"}}" } }, 401);
                Pump pump;
                Seen seen;
                StreamClient client (configFor (server), seen.events(), pump.poster());
                client.send ("SYS", "hello");
                pump.run ([&] { return ! seen.errors.isEmpty(); }, 8000);
                everything.addArray (seen.errors);
            }

            juce::Logger::setCurrentLogger (nullptr);
            everything.addArray (logger.lines);
            expect (! everything.joinIntoString ("\n").contains ("test-key"), "no error text or log line holds the key");
        }

        beginTest ("the server cannot put the key in an error");
        {
            {   // an HTTP error body that echoes the key
                LoopbackServer server ({ { 0, "{\"error\":{\"message\":\"bad key test-key, try test-key again\"}}" } }, 429);
                Pump pump;
                Seen seen;
                StreamClient client (configFor (server), seen.events(), pump.poster());
                client.send ("SYS", "hello");
                pump.run ([&] { return ! seen.errors.isEmpty(); }, 8000);
                expectEquals (seen.errors.joinIntoString ("|"), juce::String ("Claude answered 429: bad key [key], try [key] again"));
            }

            {   // a stream error event that echoes the key
                LoopbackServer server ({ { 0, "event: error\ndata: {\"type\":\"error\",\"error\":{\"message\":\"rejected test-key\"}}\n\n" } });
                Pump pump;
                Seen seen;
                StreamClient client (configFor (server), seen.events(), pump.poster());
                client.send ("SYS", "hello");
                pump.run ([&] { return ! seen.errors.isEmpty(); }, 8000);
                expectEquals (seen.errors.joinIntoString ("|"), juce::String ("Claude stopped: rejected [key]"));
            }
        }

        const auto delta = [] (const char* t)
        {
            return std::string ("event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"delta\":{\"type\":\"text_delta\",\"text\":\"") + t + "\"}}\n\n";
        };
        const std::string stop = "event: message_stop\ndata: {\"type\":\"message_stop\"}\n\n";

        beginTest ("client destroyed mid-stream");
        {
            LoopbackServer server ({ { 0, delta ("a") }, { 0, delta ("b") }, { 3000, stop } });
            Pump pump;
            Seen seen;
            auto client = std::make_unique<StreamClient> (configFor (server), seen.events(), pump.poster());
            client->send ("SYS", "hello");

            // Let both texts reach the queue without running them, run only "a", then destroy the client with "b" still queued.
            const auto end = juce::Time::getMillisecondCounter() + 8000;

            while (pump.size() < 2 && juce::Time::getMillisecondCounter() < end)
                juce::Thread::sleep (2);

            expect (pump.size() >= 2, "both texts are queued");
            pump.runOne();
            client.reset();
            pump.run ({}, 500);

            expectEquals (seen.text(), juce::String ("a"));
            expect (seen.done == 0 && seen.errors.isEmpty(), "no callback after the client is gone");
        }

        beginTest ("a second send on one client drops the first's late text");
        {
            LoopbackServer server ({ { 0, delta ("x") }, { 200, delta ("y") }, { 0, stop } });
            Pump pump;
            Seen seen;
            StreamClient client (configFor (server), seen.events(), pump.poster());
            client.send ("SYS", "one");

            const auto end = juce::Time::getMillisecondCounter() + 8000;

            while (pump.size() < 1 && juce::Time::getMillisecondCounter() < end)
                juce::Thread::sleep (2);

            expect (pump.size() >= 1, "the first request's text is queued, not yet run");
            client.send ("SYS", "two");   // the queued text is now stale
            pump.run ([&] { return seen.done > 0; }, 8000);

            expectEquals (seen.text(), juce::String ("xy"));   // only the second request's "x" and "y"
            expectEquals (seen.done, 1);
            expect (seen.errors.isEmpty());
        }
    }
};

static StreamClientTests streamClientTests;
