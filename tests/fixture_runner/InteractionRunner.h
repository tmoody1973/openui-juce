#pragma once

#include "FixtureCase.h"
#include <openui_juce/openui_juce.h>

namespace openui::fixtures
{
    /** The level-2 check of a case with interactions.json (README, "Action and form cases"): a port
        of the reference's headless runner (lang-core conformance.interactions.test.ts with
        headless.ts, d347e54). Loads input.oui into a lang::Runtime, plays each `type`, `click` and
        `tool` step through test Form, Input and Button controls, then compares the host events, the
        state and the tool calls. Returns the differences, empty when the replay passes. */
    juce::StringArray runInteractions (const FixtureCase&, const lang::Library&, const lang::FunctionMap&);
}
