#pragma once

#include <juce_core/juce_core.h>

namespace openui::lang
{
    /** Built-in function names of spec 3.4 (they need `@`). */
    const juce::StringArray& builtinFunctionNames();
    const juce::StringArray& builtinActionNames();
    bool isBuiltinFunction (const juce::String& name);

    /** Built-in step (action) names of spec 6.3. */
    bool isBuiltinAction (const juce::String& name);

    /** Calls a built-in function of spec 3.4 with evaluated arguments.
        @Each is not one: the evaluator runs it, because its template is evaluated per element. */
    juce::var callBuiltin (const juce::String& name, const juce::Array<juce::var>& args);
}
