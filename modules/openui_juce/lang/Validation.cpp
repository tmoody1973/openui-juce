#include "Validation.h"
#include "Text.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <regex>
#include <string>
#include <vector>

namespace openui::lang
{
    namespace
    {
        bool validationIsNumber (const juce::var& v)  { return v.isInt() || v.isInt64() || v.isDouble(); }

        bool validationIsEmpty (const juce::var& v)
        {
            if (v.isVoid() || v.isUndefined())  return true;
            if (v.isString())                   return v.toString().isEmpty();
            if (auto* array = v.getArray())     return array->isEmpty();
            if (auto* object = v.getDynamicObject())  return object->getProperties().size() == 0;
            return false;
        }

        /** A longer pattern is never compiled (a model-written regex can be made to run for ever). Nor is one
            that validationRunsAway() flags: both count as a failed rule, not a pass. */
        constexpr int maxPatternLength = 512;

        /** True when `p` has `{n,}` at `i` (an unbounded repeat); `length` is its size. */
        bool validationOpenBrace (const std::string& p, size_t i, size_t& length)
        {
            size_t j = i + 1;
            const auto digits = [&] { const auto from = j; while (j < p.size() && p[j] >= '0' && p[j] <= '9') ++j; return j > from; };

            if (! digits() || j >= p.size() || p[j] != ',')
                return false;

            ++j;
            digits();
            length = j + 1 - i;
            return j < p.size() && p[j] == '}' && p[j - 1] == ',';
        }

        /** Whether `\e` (e a class letter or punctuation) matches `ch`; nothing when it is not understood. */
        std::optional<bool> validationEscapeMatches (char e, char ch)
        {
            const bool word = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
            const bool digit = ch >= '0' && ch <= '9';
            const bool space = ch == ' ' || (ch >= '\t' && ch <= '\r');

            switch (e)
            {
                case 'w': return word;
                case 'W': return ! word;
                case 'd': return digit;
                case 'D': return ! digit;
                case 's': return space;
                case 'S': return ! space;
                default:  break;
            }

            const bool punctuation = e > ' ' && e < 127 && ! ((e >= 'a' && e <= 'z') || (e >= 'A' && e <= 'Z') || (e >= '0' && e <= '9'));
            return punctuation ? std::optional<bool> (e == ch) : std::nullopt;
        }

        /** Whether one atom (`.`, `\w`, `[a-z-]`, a literal) matches `ch`; nothing when it cannot be parsed confidently. */
        std::optional<bool> validationAtomMatches (const std::string& a, char ch)
        {
            if (a == ".")       return true;
            if (a[0] == '\\')   return a.size() > 1 ? validationEscapeMatches (a[1], ch) : std::nullopt;
            if (a[0] != '[')    return a[0] == ch;

            const auto negated = a.size() > 1 && a[1] == '^';
            size_t i = negated ? 2 : 1;
            const auto end = a.size() - 1;
            bool hit = false;

            while (i < end)
            {
                char lo = a[i];

                if (lo == '\\')
                {
                    if (i + 1 >= end)  return std::nullopt;

                    const auto inClass = validationEscapeMatches (a[i + 1], ch);
                    const auto e = a[i + 1];
                    i += 2;

                    if (e == 'w' || e == 'W' || e == 'd' || e == 'D' || e == 's' || e == 'S')  { hit = hit || *inClass; continue; }
                    if (! inClass)  return std::nullopt;

                    lo = e;
                }
                else
                {
                    ++i;
                }

                if (i + 1 < end && a[i] == '-')
                {
                    const auto hi = a[i + 1];

                    if (hi == '\\' || hi < lo)  return std::nullopt;

                    hit = hit || (ch >= lo && ch <= hi);
                    i += 2;
                }
                else
                {
                    hit = hit || ch == lo;
                }
            }

            return negated ? ! hit : hit;
        }

        struct ValidationAtom { std::string text; bool unbounded = false, quantified = false; };

        /** Splits a group body into flat atoms with their quantifiers; false for anything else (a nested group, `|`, an anchor). */
        bool validationSplitAtoms (const std::string& s, std::vector<ValidationAtom>& out)
        {
            const auto n = s.size();
            size_t i = 0;

            while (i < n)
            {
                const auto start = i;
                const auto c = s[i];

                if (std::string ("()|*+?{}^$").find (c) != std::string::npos)  return false;

                if (c == '\\')       { if (i + 1 >= n)  return false;  i += 2; }
                else if (c == '[')   { for (++i; i < n && s[i] != ']'; i += (s[i] == '\\' ? 2 : 1)) {} if (i >= n)  return false;  ++i; }
                else                 { ++i; }

                ValidationAtom atom { s.substr (start, i - start) };
                size_t length = 0;

                if (i < n && (s[i] == '*' || s[i] == '+'))                  { atom.quantified = atom.unbounded = true;  ++i; }
                else if (i < n && s[i] == '?')                              { atom.quantified = true;  ++i; }
                else if (i < n && s[i] == '{' && validationOpenBrace (s, i, length))  { atom.quantified = atom.unbounded = true;  i += length; }
                else if (i < n && s[i] == '{')
                {
                    const auto close = s.find ('}', i);

                    if (close == std::string::npos)  return false;

                    atom.quantified = true;
                    i = close + 1;
                }

                if (atom.quantified && i < n && s[i] == '?')  ++i;   // lazy

                out.push_back (std::move (atom));
            }

            return ! out.empty();
        }

        /** A repeated group is unambiguous when its first or last atom is a single literal separator and the group
            holds exactly one other quantified atom (any quantifier), which cannot match the separator
            (`(\.[a-z]+)*`, `([\w-]+\.)+`): each repeat then ends where the separator is, so there is exactly one
            way to split the text. Two quantified atoms, or a bounded one that can match the separator, are flagged. */
        bool validationUnambiguousGroup (const std::string& body)
        {
            std::vector<ValidationAtom> atoms;

            if (! validationSplitAtoms (body, atoms) || atoms.size() < 2)
                return false;

            const auto separatorOf = [] (const ValidationAtom& a) -> std::optional<char>
            {
                if (a.quantified)  return std::nullopt;
                if (a.text.size() == 1 && a.text[0] != '.')  return a.text[0];
                if (a.text.size() == 2 && a.text[0] == '\\' && validationEscapeMatches (a.text[1], a.text[1]).value_or (false)
                    && a.text[1] != 'w' && a.text[1] != 'd' && a.text[1] != 's')
                    return a.text[1];
                return std::nullopt;
            };

            for (const auto* end : { &atoms.front(), &atoms.back() })
            {
                const auto separator = separatorOf (*end);

                if (! separator)
                    continue;

                // Exactly one quantified atom besides the separator, of any kind (`?` and `{n,m}` included: two
                // quantified atoms in one iteration, or a bounded one that can match the separator, make the split
                // ambiguous), and it cannot match the separator.
                const ValidationAtom* only = nullptr;
                int quantifiedAtoms = 0;

                for (const auto& a : atoms)
                    if (&a != end && a.quantified)
                    {
                        only = &a;
                        ++quantifiedAtoms;
                    }

                if (quantifiedAtoms != 1)
                    continue;

                const auto matches = validationAtomMatches (only->text, *separator);

                if (matches.has_value() && ! *matches)
                    return true;
            }

            return false;
        }

        /** True for a quantified group that contains an unbounded quantifier, or whose alternatives
            overlap (one starts with another, as in `(a|a)+` or `(a|ab)+`). libc++'s std::regex
            bounds backtracking itself (it throws error_complexity, which validationSearch turns into a pass), but
            libstdc++ and MSVC do not, so on Linux and Windows these shapes can run for exponential time. Rejecting
            them up front also gives the same verdict on every platform. A plain scan, kept
            conservative: it also rejects safe patterns of that shape such as `(ab+)+`, except a group whose first or last
            atom is a separator that its one quantified atom cannot match (see validationUnambiguousGroup). Escapes and
            character classes are skipped, so `\+` and `[+*]` count as literals. */
        bool validationRunsAway (const std::string& p)
        {
            struct Group { size_t start; bool quantified; std::vector<size_t> bars; };
            std::vector<Group> groups { { 0, false, {} } };
            const auto n = p.size();
            size_t i = 0;

            while (i < n)
            {
                const auto c = p[i];
                size_t braceLength = 0;

                if (c == '\\')       { i += 2; continue; }
                if (c == '[')        { for (++i; i < n && p[i] != ']'; i += (p[i] == '\\' ? 2 : 1)) {} ++i; continue; }
                if (c == '(')        { groups.push_back ({ i + 1, false, {} }); }
                else if (c == '|')   { groups.back().bars.push_back (i); }
                else if (c == '*' || c == '+')  { groups.back().quantified = true; }
                else if (c == '{' && validationOpenBrace (p, i, braceLength))  { groups.back().quantified = true; i += braceLength; continue; }
                else if (c == ')' && groups.size() > 1)
                {
                    const auto group = groups.back();
                    groups.pop_back();
                    size_t ignored = 0;
                    const bool repeated = i + 1 < n && (p[i + 1] == '*' || p[i + 1] == '+' || (p[i + 1] == '{' && validationOpenBrace (p, i + 1, ignored)));

                    if (repeated && group.quantified && ! validationUnambiguousGroup (p.substr (group.start, i - group.start)))
                        return true;

                    if (repeated && ! group.bars.empty())
                    {
                        std::vector<std::string> branches;
                        size_t from = group.start;

                        for (const auto bar : group.bars)  { branches.push_back (p.substr (from, bar - from)); from = bar + 1; }

                        branches.push_back (p.substr (from, i - from));

                        for (size_t a = 0; a < branches.size(); ++a)
                            for (size_t b = a + 1; b < branches.size(); ++b)
                                if (branches[a].compare (0, branches[b].size(), branches[b]) == 0 || branches[b].compare (0, branches[a].size(), branches[a]) == 0)
                                    return true;
                    }

                    groups.back().quantified = groups.back().quantified || group.quantified;
                }

                ++i;
            }

            return false;
        }

        /** True when the pattern matches somewhere in `text`. An invalid or too complex
            pattern returns `fallback` instead of throwing. */
        bool validationSearch (const juce::String& pattern, const juce::String& text, bool fallback)
        {
            try
            {
                return std::regex_search (text.toStdString(), std::regex (pattern.toStdString(), std::regex::ECMAScript));
            }
            catch (const std::exception&)
            {
                return fallback;
            }
        }

        /** Length in characters of the longest ECMAScript StrDecimalLiteral prefix of `s` (after
            leading whitespace), or 0 when there is none. Mirrors parseFloat. */
        size_t validationNumberPrefix (const juce::String& s, double& value)
        {
            const auto text = s.toStdString();
            size_t i = 0;
            const auto digits = [&] { const auto from = i; while (i < text.size() && text[i] >= '0' && text[i] <= '9') ++i; return i - from; };

            if (i < text.size() && (text[i] == '+' || text[i] == '-'))
                ++i;

            if (text.compare (i, 8, "Infinity") == 0)
            {
                value = text[0] == '-' ? -INFINITY : INFINITY;
                return i + 8;
            }

            const auto whole = digits();
            size_t fraction = 0;

            if (i < text.size() && text[i] == '.')
            {
                const auto dot = i++;
                fraction = digits();

                if (whole == 0 && fraction == 0)
                    i = dot;
            }

            if (whole == 0 && fraction == 0)
                return 0;

            if (i < text.size() && (text[i] == 'e' || text[i] == 'E'))
            {
                const auto mark = i++;

                if (i < text.size() && (text[i] == '+' || text[i] == '-'))
                    ++i;

                if (digits() == 0)
                    i = mark;
            }

            value = parseDecimal (juce::String (text.substr (0, i)));
            return i;
        }

        bool validationIsNumeric (const juce::var& v)
        {
            if (validationIsNumber (v))
                return ! std::isnan ((double) v);

            if (! v.isString())
                return false;

            const auto trimmed = v.toString().trim();
            double ignored = 0;
            return trimmed.isNotEmpty() && validationNumberPrefix (trimmed, ignored) > 0;
        }

        /** The numeric value for min and max: a number, or a string's ECMAScript parseFloat (Task 6
            ruling): leading whitespace skipped, the longest numeric prefix ("12abc" is 12). No prefix
            is NaN, which no comparison fails, so the rule passes. */
        std::optional<double> validationNumberOf (const juce::var& v)
        {
            if (validationIsNumber (v))
                return (double) v;

            if (! v.isString())
                return std::nullopt;

            double result = 0;

            if (validationNumberPrefix (v.toString().trim(), result) > 0)
                return result;

            return std::nullopt;
        }

        /** A string's length in UTF-16 code units, as JavaScript counts it; an array's size. */
        std::optional<double> validationLengthOf (const juce::var& v)
        {
            if (v.isString())
                return (double) (juce::CharPointer_UTF16::getBytesRequiredFor (v.toString().getCharPointer()) / 2);

            if (auto* array = v.getArray())
                return (double) array->size();

            return std::nullopt;
        }

        bool validationRuleFails (const juce::String& rule, const juce::var& arg, const juce::var& value)
        {
            if (rule == "required")  return (bool) arg && validationIsEmpty (value);

            if (validationIsEmpty (value))
                return false;

            if (rule == "email")    return (bool) arg && value.isString() && ! validationSearch (R"(^[^\s@]+@[^\s@]+\.[^\s@]+$)", value.toString(), true);
            if (rule == "url")      return (bool) arg && value.isString() && ! validationSearch (R"(^[A-Za-z][A-Za-z0-9+.\-]*://[^\s/?#]+[^\s]*$)", value.toString(), true);
            if (rule == "numeric")  return (bool) arg && ! validationIsNumeric (value);

            if (rule == "pattern")
                return arg.isString() && value.isString()
                    && (arg.toString().length() > maxPatternLength || validationRunsAway (arg.toString().toStdString()) || ! validationSearch (arg.toString(), value.toString(), true));

            if (! validationIsNumber (arg))
                return false;

            if (rule == "minLength" || rule == "maxLength")
            {
                const auto length = validationLengthOf (value);
                return length.has_value() && (rule == "minLength" ? *length < (double) arg : *length > (double) arg);
            }

            if (rule == "min" || rule == "max")
            {
                const auto number = validationNumberOf (value);
                return number.has_value() && (rule == "min" ? *number < (double) arg : *number > (double) arg);
            }

            return false;
        }
    }

    std::optional<juce::String> firstFailingRule (const juce::var& value, const juce::var& rules)
    {
        auto* object = rules.getDynamicObject();

        if (object == nullptr)
            return std::nullopt;

        try
        {
            for (const auto& entry : object->getProperties())
                if (validationRuleFails (entry.name.toString(), entry.value, value))
                    return entry.name.toString();
        }
        catch (const std::exception&)
        {
            // A rule that cannot be evaluated counts as passing, like an invalid pattern.
        }

        return std::nullopt;
    }
}
