#pragma once

#include <juce_core/juce_core.h>
#include <vector>

namespace openui::fixtures
{
    /** One conformance case: a folder under spec/fixtures/1.0/<area>/<NNN-name>/. */
    struct FixtureCase
    {
        juce::String area, name;
        juce::File dir;
        bool streaming = false;     // chunks.json instead of input.oui
        bool editing = false;       // patch.oui
        bool interactions = false;  // interactions.json (level 2)
        bool validation = false;    // validation.json instead of a program
        juce::var replay;           // interactions.json parsed, void when absent or invalid
    };

    /** Every case folder under each area folder of `fixturesRoot`, sorted by area then name. */
    std::vector<FixtureCase> discoverCases (const juce::File& fixturesRoot);
}
