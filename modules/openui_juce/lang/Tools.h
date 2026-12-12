#pragma once

#include <juce_core/juce_core.h>
#include <functional>

namespace openui::lang
{
    /** A tool's answer: data, or an error with its spec 8.2 code ("tool-error", "mcp-error"). */
    struct ToolResult
    {
        bool ok = true;
        juce::var data;
        juce::String code, message;
    };

    /** Spec 6.4: the host's tools. `call` may answer at once or later, on the runtime's thread. */
    class ToolProvider
    {
    public:
        virtual ~ToolProvider() = default;
        virtual juce::StringArray toolNames() const = 0;
        virtual void call (const juce::String& tool, const juce::var& args, std::function<void (ToolResult)> done) = 0;
    };
}
