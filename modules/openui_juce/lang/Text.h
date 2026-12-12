#pragma once

#include <juce_core/juce_core.h>
#include <string>

// Small text helpers shared by the lang pipeline. The scanners work on UTF-32 so that
// offsets are code points and random access is O(1).
namespace openui::lang
{
    using U32 = std::u32string;

    inline U32 toU32 (const juce::String& s)
    {
        U32 out;
        out.reserve ((size_t) s.length());

        for (auto p = s.getCharPointer(); ! p.isEmpty();)
            out.push_back ((char32_t) p.getAndAdvance());

        return out;
    }

    inline juce::String fromU32 (const char32_t* begin, size_t length)
    {
        auto* start = reinterpret_cast<const juce::juce_wchar*> (begin);
        return juce::String (juce::CharPointer_UTF32 (start), juce::CharPointer_UTF32 (start + length));
    }

    inline juce::String fromU32 (const U32& s)  { return fromU32 (s.data(), s.size()); }

    inline bool isIdentStart (char32_t c)  { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
    inline bool isIdentChar (char32_t c)   { return isIdentStart (c) || (c >= '0' && c <= '9'); }

    /** The reserved words the lexer turns into literal tokens: never plain names (Lexer and Serializer share this). */
    inline bool isKeyword (const juce::String& word)  { return word == "true" || word == "false" || word == "null"; }
    inline bool isDigit (char32_t c)       { return c >= '0' && c <= '9'; }
    inline bool isSpace (char32_t c)       { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

    /** True when text[begin, end) starts a statement: optional spaces, `$`?, a name, spaces, `=`
        not followed by `=` (the reference implementation's STATEMENT_START). */
    inline bool startsStatement (const U32& text, size_t begin, size_t end)
    {
        auto i = begin;

        while (i < end && isSpace (text[i]))
            ++i;

        if (i < end && text[i] == '$')
            ++i;

        if (i >= end || ! isIdentStart (text[i]))
            return false;

        while (i < end && isIdentChar (text[i]))
            ++i;

        while (i < end && (text[i] == ' ' || text[i] == '\t'))
            ++i;

        return i < end && text[i] == '=' && (i + 1 >= end || text[i + 1] != '=');
    }

    /** ECMA-262 Number::toString for finite and non-finite doubles. */
    juce::String jsNumberToString (double value);

    /** A decimal number from validated literal text, whatever the process locale
        (a plugin host may set LC_NUMERIC to a comma-decimal locale). */
    double parseDecimal (const juce::String& text);

    /** JSON with no spacing: a key for comparing values. */
    inline juce::String compactJson (const juce::var& v)
    {
        return juce::JSON::toString (v, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none));
    }
}
