#pragma once

#include "FixtureCase.h"
#include "LangAdapter.h"

namespace openui::fixtures
{
    struct PrefixStreamResult
    {
        bool supported = false;   // the case has a program (input.oui or chunks.json)
        bool crashed = false;     // an exception escaped while a prefix was evaluated
        bool mismatched = false;  // the final streamed result differs from the batch result
        juce::String why;         // what failed, or why an unsupported case was skipped
    };

    /** R4: feeds the case's program one character at a time, evaluating after every
        character, then compares the finished stream with a one-shot parse. An editing case
        also streams patch.oui one character at a time into a Runtime holding input.oui, and
        compares its programText() with mergeProgram (input, patch). */
    PrefixStreamResult runPrefixStream (const LangAdapter&, const FixtureCase&);
}
