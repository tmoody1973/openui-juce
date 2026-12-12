#pragma once

#include "Evaluator.h"

namespace openui::lang
{
    /** Spec 9.2: the rendered tree as source text. `root` comes first; every other component
        that was its own statement becomes a statement again, children before parents; props
        are positional in schema order with trailing optional nulls trimmed; state defaults
        come last. Parsing the result gives the same canonical `root`. */
    juce::String serializeProgram (const Evaluated&, const Library&);
}
