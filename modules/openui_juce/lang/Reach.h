#pragma once

#include "StreamParser.h"

#include <functional>
#include <map>
#include <set>

namespace openui::lang
{
    /** Calls `fn` on every node of the tree (recursive; for trees the parser's depth cap bounds). */
    template <typename Fn>
    void walk (const Node& node, Fn&& fn)
    {
        fn (node);

        for (const auto& child : node.children)
            walk (*child, fn);
    }

    /** Calls `fn` on every Ref that names a statement, in source order. Inside a @Each template
        its loop variable is not one (spec 3.5). Iterative: chains run 100,000 nodes deep.
        ponytail: only a loop variable written as a string literal is known here; a computed
        name binds when evaluated but still reads as a reference. */
    void walkReferences (const Node& root, const std::function<void (const Node&)>& fn);

    /** Spec 2.3 orphan reachability: `entry`, every name it reaches, and every name reached from
        state, query and mutation statements (those statements included). A referenced name with
        no statement is in the set too; it is not walked further. */
    std::set<juce::String> reachableFrom (const ProgramSnapshot&, const juce::String& entry);

    /** Spec 6.1: for each Query and Mutation statement, the queries its tool name and args read,
        directly or through referenced value statements, in first-seen order. Reading a query
        means reading its result, so the walk stops there. */
    std::map<juce::String, juce::StringArray> queriesRead (const ProgramSnapshot&);

    /** Spec 6.1 `query-cycle`: the queries that read their own result, directly or through
        other queries, given queriesRead's map. */
    std::set<juce::String> queriesInCycles (const std::map<juce::String, juce::StringArray>& reads);
}
