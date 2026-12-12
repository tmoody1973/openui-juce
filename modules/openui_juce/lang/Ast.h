#pragma once

#include <juce_core/juce_core.h>
#include <map>
#include <memory>
#include <vector>

namespace openui::lang
{
    struct Node
    {
        enum class Kind { Literal, Array, Object, Call, Ref, StateRef, Member, Index, Unary, Binary, Ternary, Assign };

        Kind kind = Kind::Literal;
        juce::String name;          // Call/Ref/StateRef name, Member field, operator, Assign target
        juce::var value;            // Literal value (void is null)
        juce::StringArray keys;     // Object keys, parallel to children
        std::vector<std::unique_ptr<Node>> children;
        bool atCall = false;        // Call written with `@`

        juce::String toDebugString() const;   // S-expression, for tests and diagnostics
        std::unique_ptr<Node> clone() const;  // deep copy

        /** A deep copy with every Ref to a bound name replaced by a literal of its value, except
            inside a nested @Each template that rebinds the name (spec 3.5: an action in a template
            captures its own element). */
        std::unique_ptr<Node> cloneWith (const std::map<juce::String, juce::var>& bindings) const;

        /** A @Each call's loop variable when written as a string literal, else empty. */
        juce::String eachVariable() const;
    };

    struct Statement
    {
        enum class Kind { Value, State, Query, Mutation };

        juce::String name;
        Kind kind = Kind::Value;
        std::unique_ptr<Node> value;
        bool neededImplicitClose = false;
    };
}
