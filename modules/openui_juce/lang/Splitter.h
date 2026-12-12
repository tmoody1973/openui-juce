#pragma once

#include "Text.h"
#include <vector>

namespace openui::lang
{
    /** One statement's text, as code-point offsets into the prepared text. */
    struct StatementSpan
    {
        int begin = 0, end = 0;
        bool complete = false;
    };

    /** Spec sections 1.4 and 4 rule 1. A span is complete when its newline has arrived at
        bracket depth zero, outside a string and an open ternary, and the next line's first
        non-whitespace character has arrived and is not `?`. With `streamEnded`, every span is
        complete. A line that does not start `name =` is its own span (the parser skips it). */
    std::vector<StatementSpan> splitStatements (const U32& prepared, bool streamEnded);
    std::vector<StatementSpan> splitStatements (const juce::String& prepared, bool streamEnded);
}
