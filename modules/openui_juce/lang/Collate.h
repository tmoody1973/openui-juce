#pragma once

#include <juce_core/juce_core.h>

namespace openui::lang
{
    /** ECMAScript `localeCompare` with no arguments, approximated (spec 3.4 @Sort): negative when
        `a` sorts first. Three levels: base letter (accents and case folded), then accent, then
        case with lowercase first. Other characters compare by code point. */
    int localeCompare (const juce::String& a, const juce::String& b);
}
