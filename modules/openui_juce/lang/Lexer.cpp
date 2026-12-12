#include "Lexer.h"
#include "Text.h"

#include <cstdlib>

// Ported from @openuidev/lang-core lexer.ts (MIT, see spec/LICENSE.upstream).
namespace openui::lang
{
    namespace
    {
        bool isValueToken (TokenType t)
        {
            using T = TokenType;
            return t == T::Number || t == T::String || t == T::Identifier || t == T::ComponentName
                || t == T::RParen || t == T::RBracket || t == T::True || t == T::False || t == T::Null
                || t == T::StateName || t == T::FunctionName;
        }

        int hexValue (char32_t c)
        {
            if (c >= '0' && c <= '9') return (int) (c - '0');
            if (c >= 'a' && c <= 'f') return (int) (c - 'a' + 10);
            if (c >= 'A' && c <= 'F') return (int) (c - 'A' + 10);
            return -1;
        }

        /** Four hex digits at s[at], or -1. */
        int readHex4 (const U32& s, size_t at)
        {
            if (at + 4 > s.size())
                return -1;

            int code = 0;

            for (size_t i = at; i < at + 4; ++i)
            {
                const auto h = hexValue (s[i]);

                if (h < 0)
                    return -1;

                code = code * 16 + h;
            }

            return code;
        }

        /** A double-quoted string from s[i] (the opening quote); JSON escapes. Advances i. */
        U32 readDoubleQuoted (const U32& s, size_t& i)
        {
            U32 out;
            ++i;

            while (i < s.size())
            {
                const auto c = s[i];

                if (c == '"')
                {
                    ++i;
                    break;
                }

                if (c != '\\')
                {
                    out.push_back (c);
                    ++i;
                    continue;
                }

                if (i + 1 >= s.size())
                {
                    ++i;
                    break;
                }

                const auto e = s[i + 1];
                i += 2;

                switch (e)
                {
                    case 'n': out.push_back ('\n'); break;
                    case 't': out.push_back ('\t'); break;
                    case 'r': out.push_back ('\r'); break;
                    case 'b': out.push_back ('\b'); break;
                    case 'f': out.push_back ('\f'); break;
                    case 'u':
                    {
                        auto code = readHex4 (s, i);

                        if (code < 0)
                        {
                            out.push_back ('u');   // partial escape: implementation-defined (spec 1.6)
                            break;
                        }

                        i += 4;

                        if (code >= 0xD800 && code <= 0xDBFF && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u')
                        {
                            const auto low = readHex4 (s, i + 2);

                            if (low >= 0xDC00 && low <= 0xDFFF)
                            {
                                code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                                i += 6;
                            }
                        }

                        out.push_back (code >= 0xD800 && code <= 0xDFFF ? char32_t (0xFFFD) : char32_t (code));
                        break;
                    }
                    default: out.push_back (e); break;   // \" \\ \/ and unknown escapes
                }
            }

            return out;
        }

        /** A single-quoted string: only \' \\ \n \t are escapes; others keep the character. */
        U32 readSingleQuoted (const U32& s, size_t& i)
        {
            U32 out;
            ++i;

            while (i < s.size())
            {
                const auto c = s[i];

                if (c == '\'')
                {
                    ++i;
                    break;
                }

                if (c == '\\')
                {
                    if (++i >= s.size())
                        break;

                    const auto e = s[i++];
                    out.push_back (e == 'n' ? char32_t ('\n') : e == 't' ? char32_t ('\t') : e);
                    continue;
                }

                out.push_back (c);
                ++i;
            }

            return out;
        }

        /** -?digits(.digits)?(e[+-]?digits)? from s[i]. The value is void when the exponent has no digits. */
        Token readNumber (const U32& s, size_t& i)
        {
            const auto start = i;
            bool usable = true;

            if (s[i] == '-')
                ++i;

            while (i < s.size() && isDigit (s[i]))
                ++i;

            if (i + 1 < s.size() && s[i] == '.' && isDigit (s[i + 1]))
            {
                ++i;

                while (i < s.size() && isDigit (s[i]))
                    ++i;
            }

            if (i < s.size() && (s[i] == 'e' || s[i] == 'E'))
            {
                ++i;

                if (i < s.size() && (s[i] == '+' || s[i] == '-'))
                    ++i;

                usable = i < s.size() && isDigit (s[i]);

                while (i < s.size() && isDigit (s[i]))
                    ++i;
            }

            Token t;
            t.type = TokenType::Number;
            t.text = fromU32 (s.data() + start, i - start);

            if (usable)
                t.value = parseDecimal (t.text);

            return t;
        }

        juce::String readName (const U32& s, size_t& i)
        {
            const auto start = i;

            while (i < s.size() && isIdentChar (s[i]))
                ++i;

            return fromU32 (s.data() + start, i - start);
        }
    }

    std::vector<Token> lex (const juce::String& text)
    {
        const auto s = toU32 (text);
        std::vector<Token> tokens;
        size_t i = 0;

        auto add = [&] (TokenType type, juce::String tokenText, size_t begin, juce::var value = {})
        {
            tokens.push_back ({ type, std::move (tokenText), std::move (value), (int) begin, (int) i });
        };

        auto simple = [&] (TokenType type, const char* tokenText, size_t length)
        {
            const auto begin = i;
            i += length;
            add (type, tokenText, begin);
        };

        while (i < s.size())
        {
            const auto c = s[i];
            const auto next = i + 1 < s.size() ? s[i + 1] : char32_t (0);
            const auto begin = i;

            if (c == ' ' || c == '\t' || c == '\r')                 { ++i; continue; }
            if (c == '\n')                                           { simple (TokenType::Newline, "\n", 1); continue; }
            if (c == '(')                                            { simple (TokenType::LParen, "(", 1); continue; }
            if (c == ')')                                            { simple (TokenType::RParen, ")", 1); continue; }
            if (c == '[')                                            { simple (TokenType::LBracket, "[", 1); continue; }
            if (c == ']')                                            { simple (TokenType::RBracket, "]", 1); continue; }
            if (c == '{')                                            { simple (TokenType::LBrace, "{", 1); continue; }
            if (c == '}')                                            { simple (TokenType::RBrace, "}", 1); continue; }
            if (c == ',')                                            { simple (TokenType::Comma, ",", 1); continue; }
            if (c == ':')                                            { simple (TokenType::Colon, ":", 1); continue; }
            if (c == '?')                                            { simple (TokenType::Question, "?", 1); continue; }
            if (c == '.')                                            { simple (TokenType::Dot, ".", 1); continue; }
            if (c == '=')  { next == '=' ? simple (TokenType::Op, "==", 2) : simple (TokenType::Assign, "=", 1); continue; }
            if (c == '!')  { next == '=' ? simple (TokenType::Op, "!=", 2) : simple (TokenType::Op, "!", 1); continue; }
            if (c == '>')  { next == '=' ? simple (TokenType::Op, ">=", 2) : simple (TokenType::Op, ">", 1); continue; }
            if (c == '<')  { next == '=' ? simple (TokenType::Op, "<=", 2) : simple (TokenType::Op, "<", 1); continue; }
            if (c == '&')  { simple (TokenType::Op, "&&", next == '&' ? 2 : 1); continue; }
            if (c == '|')  { simple (TokenType::Op, "||", next == '|' ? 2 : 1); continue; }
            if (c == '+' || c == '*' || c == '/' || c == '%')
            {
                const char op[2] = { (char) c, 0 };
                simple (TokenType::Op, op, 1);
                continue;
            }

            if (c == '"' || c == '\'')
            {
                const auto value = c == '"' ? readDoubleQuoted (s, i) : readSingleQuoted (s, i);
                add (TokenType::String, fromU32 (s.data() + begin, i - begin), begin, fromU32 (value));
                continue;
            }

            if (c == '-')
            {
                const bool afterValue = ! tokens.empty() && isValueToken (tokens.back().type);

                if (afterValue || ! isDigit (next))
                {
                    simple (TokenType::Op, "-", 1);
                    continue;
                }
            }

            if (isDigit (c) || c == '-')
            {
                auto t = readNumber (s, i);
                t.begin = (int) begin;
                t.end = (int) i;
                tokens.push_back (std::move (t));
                continue;
            }

            if ((c == '$' || c == '@') && isIdentStart (next))
            {
                ++i;
                const auto name = readName (s, i);
                add (c == '$' ? TokenType::StateName : TokenType::FunctionName, c == '$' ? "$" + name : name, begin);
                continue;
            }

            if (isIdentStart (c))
            {
                const auto word = readName (s, i);

                if (word == "true")       add (TokenType::True, word, begin, true);
                else if (word == "false") add (TokenType::False, word, begin, false);
                else if (word == "null")  add (TokenType::Null, word, begin);
                else                      add (c >= 'A' && c <= 'Z' ? TokenType::ComponentName : TokenType::Identifier, word, begin);

                continue;
            }

            ++i;   // any other character is skipped (spec 1.3)
        }

        tokens.push_back ({ TokenType::End, {}, {}, (int) s.size(), (int) s.size() });
        return tokens;
    }
}
