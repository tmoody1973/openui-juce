#pragma once

#include <juce_core/juce_core.h>

namespace openui::fixtures
{
    struct CompareResult
    {
        bool pass = false;
        juce::String why;   // empty when pass; otherwise the first difference, with its JSON path
    };

    /** Compares an adapter's canonical output with a case's expected.json, using the rules in
        spec/fixtures/1.0/README.md ("Comparison"):
        - only keys present in `expected` are compared;
        - `errors` and `errorObjects` are multisets, each expected entry compared on the keys
          it lists (so an entry without `statementId` matches any statement);
        - `unresolved` and `orphans` are sets;
        - everything else must be equal, with numbers compared by value (1 == 1.0). */
    CompareResult compareCanonical (const juce::var& actual, const juce::var& expected);
}
