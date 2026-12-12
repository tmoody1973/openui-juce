#pragma once

#include "Evaluator.h"

namespace openui::lang
{
    /** The canonical result of spec Appendix B and spec/fixtures/1.0/README.md:
        root, errors ({ code, statementId }), unresolved, orphans, incomplete, state. */
    juce::var toCanonical (const Evaluated&);

    /** The tree summary: a component is { type, props } with null props left out. */
    juce::var summarize (const juce::var& value);
}
