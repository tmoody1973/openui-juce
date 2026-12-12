#pragma once

#include <juce_core/juce_core.h>
#include <optional>

namespace openui::lang
{
    /** Spec 5.4: the name of the first rule, in the rules object's key order, that `value`
        fails; nothing when every rule passes. Every rule except `required` skips empty values.
        Never throws: an invalid `pattern` counts as passing. */
    std::optional<juce::String> firstFailingRule (const juce::var& value, const juce::var& rules);
}
