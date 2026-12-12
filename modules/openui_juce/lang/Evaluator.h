#pragma once

#include "Diagnostics.h"
#include "Library.h"
#include "StreamParser.h"

#include <functional>

namespace openui::lang
{
    using CustomFunction = std::function<juce::var (const juce::Array<juce::var>&)>;
    using FunctionMap = std::map<juce::String, CustomFunction>;

    /** What the runtime knows now (design 6.7): read in place of stream-end defaults. */
    struct LiveInputs
    {
        juce::var state;                                 // { "$name": value } read in place of defaults; void = defaults
        std::map<juce::String, juce::var> queryResults;  // statement -> latest result; absent = its defaults
        std::map<juce::String, juce::var> mutations;     // statement -> { status, data, error }; absent = idle
    };

    /** A Query or Mutation statement with its tool and args evaluated against the live inputs. */
    struct ToolRequest
    {
        juce::String statement, tool;
        juce::var args;
        bool mutation = false;
        bool inCycle = false;              // spec 6.1 query-cycle: never runs
        juce::StringArray readsQueries;    // queries its tool or args read, directly or through statements
    };

    /** The program evaluated against a library: the rendered tree and parse metadata. */
    struct Evaluated
    {
        juce::var root;                         // a ComponentValue, or void when nothing renders
        juce::String entry;                     // the entry statement's name (spec 2.2), empty if none
        std::vector<Diagnostic> errors;
        juce::StringArray unresolved, orphans;
        bool incomplete = false;
        juce::var state;                        // { "$name": default }, the declared defaults even with live inputs
        std::vector<ToolRequest> requests;      // every Query and Mutation, in source order
    };

    /** Spec sections 2 and 3 at the snapshot's point in the stream. Never throws: an internal
        failure is reported as a fatal `parse-exception`. */
    Evaluated evaluate (const ProgramSnapshot&, const Library&, const FunctionMap&);

    /** The same, reading current state, query results and mutation status from `live`. */
    Evaluated evaluate (const ProgramSnapshot&, const Library&, const FunctionMap&, const LiveInputs&);

    /** One stored expression (a `@Set` value, a mutation's args) against the program and live
        inputs. Never throws: an internal failure gives null and, with `errors`, a `runtime-error`.
        `errors`, when given, receives what this expression reported (not the program's own). */
    juce::var evaluateExpression (const Node&, const ProgramSnapshot&, const Library&, const FunctionMap&, const LiveInputs&,
                                  std::vector<Diagnostic>* errors = nullptr);
}
