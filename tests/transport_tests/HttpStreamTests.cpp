#include "LoopbackServer.h"
#include <openui_juce/openui_juce.h>
#include <mutex>

using namespace openui::transport;

namespace
{
    // Records what a stream calls back, with a millisecond clock, from the network thread.
    struct Recorder
    {
        std::mutex lock;
        std::vector<juce::uint32> bytesAt;
        std::string bytes;
        int status = -1;
        bool finished = false, failed = false;
        juce::uint32 finishedAt = 0;
        juce::String error;

        HttpStream::Callbacks callbacks()
        {
            HttpStream::Callbacks c;
            c.onStatus = [this] (int s) { const std::scoped_lock l (lock); status = s; };
            c.onBytes = [this] (const char* p, size_t n)
            {
                const std::scoped_lock l (lock);
                bytesAt.push_back (juce::Time::getMillisecondCounter());
                bytes.append (p, n);
            };
            c.onFailed = [this] (juce::String e) { const std::scoped_lock l (lock); failed = true; error = e; };
            c.onFinished = [this] { const std::scoped_lock l (lock); finished = true; finishedAt = juce::Time::getMillisecondCounter(); };
            return c;
        }

        bool done()     { const std::scoped_lock l (lock); return finished || failed; }
        size_t byteCalls()  { const std::scoped_lock l (lock); return bytesAt.size(); }
    };

    bool waitFor (const std::function<bool()>& condition, int timeoutMs)
    {
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;

        while (! condition() && juce::Time::getMillisecondCounter() < end)
            juce::Thread::sleep (5);

        return condition();
    }

    HttpRequest requestTo (const LoopbackServer& server, int idleMs = 20000)
    {
        HttpRequest r;
        r.url = juce::URL ("http://127.0.0.1:" + juce::String (server.port()) + "/v1/messages");
        r.headers = "X-Test: yes\r\ncontent-type: application/json";
        r.body = "{\"hello\":\"world\"}";
        r.idleTimeoutMs = idleMs;
        return r;
    }
}

class HttpStreamTests final : public juce::UnitTest
{
public:
    HttpStreamTests() : juce::UnitTest ("HTTP stream and SSE", "transport") {}

    void runTest() override
    {
        beginTest ("split across reads");
        {
            SseParser p;
            expectEquals ((int) p.push ("data: caf\xc3", 10).size(), 0);
            const auto events = p.push ("\xa9\n\n", 3);
            expectEquals ((int) events.size(), 1);

            if (events.size() == 1)
                expectEquals (events[0].data, juce::String (juce::CharPointer_UTF8 ("caf\xc3\xa9")));

            const std::string crlf = "event: a\r\ndata: x\r\n\r\n";
            const auto second = p.push (crlf.data(), crlf.size());
            expectEquals ((int) second.size(), 1);

            if (second.size() == 1)
            {
                expectEquals (second[0].event, juce::String ("a"));
                expectEquals (second[0].data, juce::String ("x"));
            }

            const std::string multi = ": comment\ndata: one\ndata: two\n\n";
            const auto third = p.push (multi.data(), multi.size());
            expectEquals ((int) third.size(), 1);

            if (third.size() == 1)
                expectEquals (third[0].data, juce::String ("one\ntwo"));

            // A byte-at-a-time feed finds the same events.
            SseParser q;
            std::vector<SseEvent> all;

            for (char c : crlf + multi)
                for (auto& e : q.push (&c, 1))
                    all.push_back (e);

            expectEquals ((int) all.size(), 2);
            expectEquals ((int) q.finish().size(), 0);

            SseParser cut;
            cut.push ("data: tail", 10);
            expectEquals ((int) cut.finish().size(), 0, "an unterminated line is discarded at the end of the stream");

            SseParser half;
            half.push ("data: x\n", 8);
            expectEquals ((int) half.finish().size(), 0, "an event without its blank line is discarded");
        }

        beginTest ("bytes arrive before the body ends");
        {
            LoopbackServer::Script script;

            for (int i = 0; i < 5; ++i)
                script.emplace_back (200, "event: e\ndata: " + std::to_string (i) + "\n\n");

            LoopbackServer server (script);
            Recorder rec;
            HttpStream stream (requestTo (server), rec.callbacks());
            const auto began = juce::Time::getMillisecondCounter();
            stream.start();
            expect (waitFor ([&] { return rec.done(); }, 8000), "the stream ends");

            const std::scoped_lock l (rec.lock);
            juce::String times;

            for (auto t : rec.bytesAt)
                times << (int) (t - began) << " ";

            logMessage ("byte-call arrival ms after start: " + times + "| finished at " + juce::String ((int) (rec.finishedAt - began)));
            expect (rec.finished && ! rec.failed, "it finished cleanly: " + rec.error);
            expectEquals (rec.status, 200);
            expect (! rec.bytesAt.empty() && rec.finishedAt - rec.bytesAt.front() >= 600,
                    "the first bytes come at least 600 ms before the body ends");
            expectEquals (juce::String (rec.bytes), juce::String ("event: e\ndata: 0\n\nevent: e\ndata: 1\n\nevent: e\ndata: 2\n\n"
                                                                    "event: e\ndata: 3\n\nevent: e\ndata: 4\n\n"));
        }

        beginTest ("request carries method, headers and body");
        {
            LoopbackServer server ({ { 0, "data: x\n\n" } });
            Recorder rec;
            HttpStream stream (requestTo (server), rec.callbacks());
            stream.start();
            expect (waitFor ([&] { return rec.done(); }, 8000));

            const auto req = juce::String (server.lastRequest());
            expect (req.startsWith ("POST /v1/messages "), req.substring (0, 40));
            expect (req.containsIgnoreCase ("X-Test: yes"));
            expect (req.containsIgnoreCase ("content-type: application/json"));
            expect (req.endsWith ("{\"hello\":\"world\"}"), "request ends: " + req.getLastCharacters (60).quoted());
        }

        beginTest ("idle timeout fails the request");
        {
            LoopbackServer server ({ { 0, "data: one\n\n" }, { 4000, "" } });
            Recorder rec;
            HttpStream stream (requestTo (server, 300), rec.callbacks());
            const auto began = juce::Time::getMillisecondCounter();
            stream.start();
            expect (waitFor ([&] { return rec.done(); }, 1000), "it ends within 1 s");

            const std::scoped_lock l (rec.lock);
            logMessage ("idle timeout ended after " + juce::String ((int) (juce::Time::getMillisecondCounter() - began)) + " ms");
            expect (rec.failed, "onFailed was called");
            expect (! rec.finished, "onFinished was not called");
        }

        beginTest ("cancel stops at once");
        {
            LoopbackServer server ({ { 0, "data: one\n\n" }, { 5000, "data: two\n\n" } });
            Recorder rec;
            auto stream = std::make_unique<HttpStream> (requestTo (server), rec.callbacks());
            stream->start();
            expect (waitFor ([&] { return rec.byteCalls() > 0; }, 5000), "bytes arrived");

            const auto before = juce::Time::getMillisecondCounter();
            stream->cancel();
            stream.reset();
            const auto took = juce::Time::getMillisecondCounter() - before;
            logMessage ("cancel and destroy took " + juce::String ((int) took) + " ms");
            expect (took < 500, "the destructor returns within 500 ms: " + juce::String ((int) took));

            const auto calls = rec.byteCalls();
            juce::Thread::sleep (200);
            expectEquals ((int) rec.byteCalls(), (int) calls, "no callback after it returns");
            expect (! rec.finished && ! rec.failed, "neither end callback after a cancel");
        }

        beginTest ("HTTP error status is reported");
        {
            LoopbackServer server ({ { 0, "{\"error\":{\"message\":\"bad key\"}}" } }, 401);
            Recorder rec;
            HttpStream stream (requestTo (server), rec.callbacks());
            stream.start();
            expect (waitFor ([&] { return rec.done(); }, 8000));

            const std::scoped_lock l (rec.lock);
            expectEquals (rec.status, 401);
            expectEquals (juce::String (rec.bytes), juce::String ("{\"error\":{\"message\":\"bad key\"}}"));
        }
    }
};

static HttpStreamTests httpStreamTests;
