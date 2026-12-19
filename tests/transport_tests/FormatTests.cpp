#include "StreamFixtures.h"

#include <cstdlib>

using namespace openui::transport;

namespace
{
    // Process-wide environment, as JUCE's SystemStats reads it. Windows has no setenv: _putenv_s also updates the Win32
    // environment JUCE reads there, and an empty value removes the name.
    void setEnv (const char* name, const char* value)
    {
       #if JUCE_WINDOWS
        ::_putenv_s (name, value);
       #else
        ::setenv (name, value, 1);
       #endif
    }

    void unsetEnv (const char* name)
    {
       #if JUCE_WINDOWS
        ::_putenv_s (name, "");
       #else
        ::unsetenv (name);
       #endif
    }
}

class FormatTests final : public juce::UnitTest
{
public:
    FormatTests() : juce::UnitTest ("Stream formats and request shapes", "transport") {}

    void runTest() override
    {
        using Kind = StreamDelta::Kind;

        beginTest ("claude text deltas");
        {
            juce::String text;
            int ends = 0, ignored = 0;

            for (const auto& e : streamfixtures::events ("claude-ok.sse"))
            {
                const auto d = readClaudeEvent (e);
                text << (d.kind == Kind::text ? d.text : juce::String());
                ends += d.kind == Kind::end;
                ignored += d.kind == Kind::ignore;
            }

            expectEquals (text, streamfixtures::program);
            expectEquals (ends, 1);
            expectEquals (ignored, 5);   // message_start, content_block_start, ping, content_block_stop, message_delta

            SseEvent ping { "ping", "{\"type\":\"ping\"}" };
            expect (readClaudeEvent (ping).kind == Kind::ignore);
            expect (readClaudeEvent ({ "", "not json" }).kind == Kind::ignore);
            expect (readClaudeEvent ({ "", "{\"type\":\"content_block_delta\",\"delta\":{\"type\":\"input_json_delta\"}}" }).kind == Kind::ignore);
        }

        beginTest ("claude error event");
        {
            const auto events = streamfixtures::events ("claude-error.sse");
            expectEquals ((int) events.size(), 2);

            if (events.size() == 2)
            {
                const auto d = readClaudeEvent (events[1]);
                expect (d.kind == Kind::error);
                expectEquals (d.text, juce::String ("Overloaded"));
            }
        }

        beginTest ("openai deltas and done");
        {
            juce::String text;
            int ends = 0;

            for (const auto& e : streamfixtures::events ("openai-ok.sse"))
            {
                const auto d = readOpenAiEvent (e);
                text << (d.kind == Kind::text ? d.text : juce::String());
                ends += d.kind == Kind::end;
            }

            expectEquals (text, streamfixtures::program);
            expectEquals (ends, 1);
            expect (readOpenAiEvent ({ "", "{\"error\":{\"message\":\"nope\"}}" }).kind == Kind::error);
        }

        beginTest ("claude request shape");
        {
            TransportConfig c;
            c.format = Format::claude;
            c.endpoint = juce::URL ("https://api.anthropic.com/v1/messages");
            c.model = "claude-sonnet-5-5";
            c.key = "test-key";

            const auto r = buildRequest (c, "SYSTEM", "make pads");
            const auto body = juce::JSON::parse (r.body);

            expectEquals (r.url.toString (false), juce::String ("https://api.anthropic.com/v1/messages"));
            expect ((bool) body.getProperty ("stream", {}));
            expectEquals (body.getProperty ("model", {}).toString(), juce::String ("claude-sonnet-5-5"));
            expectEquals ((int) body.getProperty ("max_tokens", {}), 8192);
            expectEquals (body["system"][0]["type"].toString(), juce::String ("text"));
            expectEquals (body["system"][0]["text"].toString(), juce::String ("SYSTEM"));
            expectEquals (body["system"][0]["cache_control"]["type"].toString(), juce::String ("ephemeral"));
            expectEquals (body["messages"][0]["role"].toString(), juce::String ("user"));
            expectEquals (body["messages"][0]["content"].toString(), juce::String ("make pads"));
            expect (r.headers.contains ("anthropic-version: 2026-10-21"));
            expect (r.headers.contains ("Authorization: Bearer test-key"));
            expect (r.headers.contains ("content-type: application/json"));
            expect (! r.body.contains ("test-key"), "the key is a header only");
        }

        beginTest ("openai request shape");
        {
            TransportConfig c;
            c.format = Format::openAi;
            c.endpoint = juce::URL ("http://127.0.0.1:9/v1/");
            c.model = "m";
            c.key = "test-key";

            const auto r = buildRequest (c, "SYSTEM", "make pads");
            const auto body = juce::JSON::parse (r.body);

            expect (r.url.toString (false).endsWith ("/v1/chat/completions"), r.url.toString (false));
            expectEquals (body["messages"][0]["role"].toString(), juce::String ("system"));
            expectEquals (body["messages"][0]["content"].toString(), juce::String ("SYSTEM"));
            expectEquals (body["messages"][1]["role"].toString(), juce::String ("user"));
            expect ((bool) body.getProperty ("stream", {}));
            expect (r.headers.contains ("Authorization: Bearer test-key"));
            expect (! r.headers.contains ("anthropic-version"));
        }

        beginTest ("configuration comes from the environment");
        {
            // Environment variables are process-wide: set, read, restore.
            const auto key = juce::SystemStats::getEnvironmentVariable ("SIXTEEN_API_KEY", {});
            unsetEnv ("SIXTEEN_API_KEY");
            unsetEnv ("SIXTEEN_ENDPOINT");
            unsetEnv ("SIXTEEN_MODEL");

            juce::String why;
            expect (! configFromEnvironment (why).has_value());
            expectEquals (why, juce::String ("No key set. Set SIXTEEN_API_KEY and restart Sixteen."));

            setEnv ("SIXTEEN_API_KEY", "test-key");
            auto c = configFromEnvironment (why);
            expect (c.has_value());

            if (c)
            {
                expect (c->format == Format::claude);
                expectEquals (c->model, juce::String ("claude-sonnet-5-5"));
            }

            setEnv ("SIXTEEN_ENDPOINT", "http://127.0.0.1:1/v1");
            setEnv ("SIXTEEN_MODEL", "other");
            c = configFromEnvironment (why);
            expect (c.has_value() && c->format == Format::openAi && c->model == "other");

            unsetEnv ("SIXTEEN_ENDPOINT");
            unsetEnv ("SIXTEEN_MODEL");

            if (key.isNotEmpty())
                setEnv ("SIXTEEN_API_KEY", key.toRawUTF8());
            else
                unsetEnv ("SIXTEEN_API_KEY");
        }
    }
};

static FormatTests formatTests;
