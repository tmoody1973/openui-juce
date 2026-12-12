#pragma once

#include <juce_core/juce_core.h>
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
