#pragma once

#include "Diagnostics.h"
#include "Library.h"
#include "StreamParser.h"

#include <functional>

namespace openui::lang
{
    using CustomFunction = std::function<juce::var (const juce::Array<juce::var>&)>;
    using FunctionMap = std::map<juce::String, CustomFunction>;

    /** The program evaluated against a library: the rendered tree and parse metadata. */
    struct Evaluated
    {
        juce::var root;                         // a ComponentValue, or void when nothing renders
        juce::String entry;                     // the entry statement's name (spec 2.2), empty if none
        std::vector<Diagnostic> errors;
        juce::StringArray unresolved, orphans;
        bool incomplete = false;
        juce::var state;                        // { "$name": default }
    };

    /** Spec sections 2 and 3 at the snapshot's point in the stream. Never throws: an internal
        failure is reported as a fatal `parse-exception`. */
    Evaluated evaluate (const ProgramSnapshot&, const Library&, const FunctionMap&);
}
