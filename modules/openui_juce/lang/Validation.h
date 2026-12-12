#pragma once

#include <juce_core/juce_core.h>
#include <optional>

namespace openui::lang
{
    /** Spec 5.4: the name of the first rule, in the rules object's key order, that `value`
        fails; nothing when every rule passes. Every rule except `required` skips empty values.
        Never throws: an invalid `pattern` counts as passing. A pattern over 512 characters, or
        with a quantified group that holds an unbounded quantifier or overlapping alternatives
        (`(a+)+`, `(a|a)+`), is never run and counts as a failed rule: std::regex on libstdc++ and MSVC has no
        backtracking limit (libc++ throws error_complexity), and this gives one verdict everywhere. */
    std::optional<juce::String> firstFailingRule (const juce::var& value, const juce::var& rules);
}
