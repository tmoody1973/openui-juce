#pragma once

#include <openui_juce/openui_juce.h>
#include "../fixture_runner/Compare.h"

// Shared by the runtime test files (RuntimeTests, ActionRuntimeTests).
namespace runtime_tests
{
    using namespace openui::lang;

    /** Records every call. With `answer` set it answers inside `call`; otherwise it keeps the
        callback in `pending` for the test to answer later. */
    struct RecordingProvider final : ToolProvider
    {
        juce::StringArray names { "listTickets", "first", "second" };
        std::vector<std::pair<juce::String, juce::var>> calls;
        std::function<ToolResult (const juce::String&, const juce::var&)> answer;
        std::vector<std::function<void (ToolResult)>> pending;

        juce::StringArray toolNames() const override  { return names; }

        void call (const juce::String& tool, const juce::var& args, std::function<void (ToolResult)> done) override
        {
            calls.emplace_back (tool, args);

            if (answer)
                done (answer (tool, args));
            else
                pending.push_back (std::move (done));
        }
    };

    inline juce::String compact (const juce::var& v)
    {
        return juce::JSON::toString (v, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none));
    }

    /** Numbers by value (42 == 42.0), as the fixture comparer. */
    inline bool sameJson (const juce::var& actual, const char* expected)
    {
        return openui::fixtures::compareCanonical (actual, juce::JSON::parse (expected)).pass;
    }

    inline HostEvent last (const std::vector<HostEvent>& events)  { return events.empty() ? HostEvent{} : events.back(); }

    inline ToolResult okResult (const char* json)  { return { true, juce::JSON::parse (json), {}, {} }; }

    inline juce::String fixtureProgram (const char* folder)
    {
        return juce::File (OPENUI_FIXTURES_DIR).getChildFile ("actions").getChildFile (folder)
                   .getChildFile ("input.oui").loadFileAsString();
    }
}
