#pragma once

#include "FixtureCase.h"

namespace openui::fixtures
{
    /** Turns one case into the canonical JSON of spec/fixtures/1.0/README.md.
        Returns a void var when the case kind is not supported yet; the runner counts that
        as a failure. Level-2 (interactions.json) and validation cases fail until an adapter
        implements them. */
    class Adapter
    {
    public:
        virtual ~Adapter() = default;
        virtual juce::var runProgram (const FixtureCase&) = 0;
    };
}
