#pragma once

#include <juce_core/juce_core.h>
#include <vector>

namespace openui::lang
{
    enum class TokenType
    {
        Identifier,     // lowercase or `_` first letter
        ComponentName,  // uppercase first letter
        StateName,      // $name (text includes the `$`)
        FunctionName,   // @name (text excludes the `@`)
        String, Number, True, False, Null,
        Op,             // == != > < >= <= + - * / % && || !
        LParen, RParen, LBracket, RBracket, LBrace, RBrace,
        Comma, Colon, Question, Dot, Assign, Newline, End
    };

    struct Token
    {
        TokenType type = TokenType::End;
        juce::String text;   // source text (operators normalised: `&` is "&&", `|` is "||")
        juce::var value;     // decoded string, or number (void for a dangling exponent)
        int begin = 0, end = 0;
    };

    /** Spec section 1.3. Never fails: unknown characters are skipped. Ends with an End token. */
    std::vector<Token> lex (const juce::String& text);
}
