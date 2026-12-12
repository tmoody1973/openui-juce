#pragma once

#include <juce_core/juce_core.h>

namespace openui::lang
{
    /** Spec 3.3: `.length` of an array, a pluck over an array, else one field. */
    juce::var readMember (const juce::var& target, const juce::String& field);

    /** Spec 3.3: `target[key]`: an array element at a whole-number key, else a field named by the key. */
    juce::var readIndex (const juce::var& target, const juce::var& key);

    /** Spec 3.2: a binary operator other than `&&` and `||` (those short-circuit, so the
        evaluator applies them), on operands already evaluated. */
    juce::var applyBinary (const juce::String& op, const juce::var& left, const juce::var& right);
}
