#pragma once

#include <juce_core/juce_core.h>

namespace openui::lang
{
    /** Built-in function names of spec 3.4 (they need `@`). */
    bool isBuiltinFunction (const juce::String& name);

    /** Built-in step (action) names of spec 6.3. */
    bool isBuiltinAction (const juce::String& name);

    /** Calls a built-in function of spec 3.4 with evaluated arguments.
        @Sort and @Each are evaluated in Milestone 2 and read as null until then. */
    juce::var callBuiltin (const juce::String& name, const juce::Array<juce::var>& args);
}
