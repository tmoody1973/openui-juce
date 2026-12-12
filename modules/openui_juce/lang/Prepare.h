#pragma once

#include <juce_core/juce_core.h>

namespace openui::lang
{
    /** Spec section 1.2 (and prompt.md section 7): keeps only `content` sections when the text
        has marker lines, extracts the program from markdown fences, strips `//` and `#`
        comments outside strings, and trims. A quote only opens a string on a code line (a
        statement line or its continuation), so an apostrophe in prose is harmless. */
    juce::String prepareSource (const juce::String& raw);
}
