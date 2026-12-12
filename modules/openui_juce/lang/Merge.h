#pragma once

#include <juce_core/juce_core.h>

namespace openui::lang
{
    /** Spec section 7: merges an edit-mode reply into the current program by statement name.
        Both texts are prepared (section 1.2) and split (1.4); a patch statement replaces the one
        of the same name in place, a new name is appended, a top-level `name = null` deletes.
        With a `root`, statements it cannot reach (orphan reachability, section 2.3) are removed;
        state declarations are kept. Statements keep their original text, joined by newlines. */
    juce::String mergeProgram (const juce::String& current, const juce::String& patch);

    /** The program shown while a patch streams (design 6.6, live patches): only complete patch
        statements replace existing names; the trailing incomplete one is appended only when its
        name is new. Nothing is deleted or removed until mergeProgram runs on the finished patch. */
    juce::String mergeProvisional (const juce::String& current, const juce::String& patchSoFar);
}
