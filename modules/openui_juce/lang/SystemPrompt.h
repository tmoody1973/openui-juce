#pragma once

#include <juce_core/juce_core.h>

namespace openui::lang
{
    /** The system prompt for a LibrarySpec and prompt options (spec/prompt.md sections 4 and 5), byte for byte what the
        reference `generateSystemPrompt ({ library, promptOptions })` of @openuidev/lang-core 1.3.0 returns for the same
        JSON. The component, function and action lines are the spec's own `signature` and `description` strings.

        Options: `preamble`, `tools`, `toolCalls`, `bindings`, `builtinFunctions`, `editMode`, `inlineMode`,
        `additionalRules`. Any other option trips a jassertfalse and is ignored. A JSON null counts as absent. */
    juce::String generateSystemPrompt (const juce::var& librarySpec, const juce::var& options);
}
