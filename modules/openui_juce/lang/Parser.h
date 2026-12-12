#pragma once

#include "Ast.h"
#include <optional>

namespace openui::lang
{
    /** Spec section 4 rule 2: closes an open string (adding `\` first if the text ends
        mid-escape), then unclosed brackets in reverse; a mismatched closer is skipped. */
    struct ClosedText
    {
        juce::String text;
        bool neededClose = false;
        int maxDepth = 0;   // deepest bracket nesting seen
    };

    ClosedText closeImplicitly (const juce::String& text);

    /** Parses one `name = expression` statement (spec 1.5, 1.6, 2.1). Returns nullopt for a
        line without that shape, for an empty expression, or past 256 levels of nesting.
        Never throws. */
    std::optional<Statement> parseStatement (const juce::String& text, bool allowImplicitClose);

    inline constexpr int maxNestingDepth = 256;
}
