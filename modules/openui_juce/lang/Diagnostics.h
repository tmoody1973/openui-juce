#pragma once

#include <juce_core/juce_core.h>

namespace openui::lang
{
    /** The error object of spec section 8.3. */
    struct Diagnostic
    {
        juce::String source, code, statementId, component, path, message, hint;
        bool warning = false;   // "severity": "warning" (only the non-fatal no-root)
        juce::String toolName;  // query and mutation errors only (spec 8.3)
    };
}
