#pragma once

#include <juce_core/juce_core.h>

namespace openui::lang
{
    /** The error object of spec section 8.3. */
    struct Diagnostic
    {
        juce::String source, code, statementId, component, path, message, hint;
        bool warning = false;   // "severity": "warning" (only the non-fatal no-root)
    };
}
