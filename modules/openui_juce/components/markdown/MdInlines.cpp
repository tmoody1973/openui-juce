#include "MdParse.h"

#include <algorithm>
#include <climits>
#include <map>
#include <string>
#include <string_view>
#include <utility>

// The parser works on UTF-32 text (std::u32string) because juce::String indexing walks UTF-8 and would make every
// scan quadratic. Every scan that can fail on an open construct is bounded or remembers its failure, so a hostile
// document (twenty thousand unclosed `*`, `[`, backticks) stays linear-ish. Nothing here throws on its own; the one
// try/catch is parseMarkdown's guard for std::bad_alloc.

namespace openui::render
{
    namespace
    {
        using U = std::u32string;
        using V = std::u32string_view;
        using Lines = std::vector<U>;

        constexpr int maxInlineDepth = 20;
        constexpr int maxBlockDepth = 16;
        constexpr int maxDestinationLength = 2048; // ponytail: a longer link destination stays plain text

        struct Ctx
        {
            bool gfm = false;           // tables, `~~` strike, autolinks
            bool hardNewlines = false;  // a single newline is a line break (textContent)
            bool math = false;          // `$$ ... $$` kept as source
            bool citations = false;     // `[1][2]`
            bool flatten = false;       // inlineOnly
        };

        // ---------------------------------------------------------------------------------------------- text helpers

        U toU (const juce::String& s)
        {
            U out;
            out.reserve ((size_t) s.length());

            for (auto p = s.getCharPointer(); ! p.isEmpty();)
                out.push_back ((char32_t) p.getAndAdvance());

            return out;
        }

        juce::String fromU (V v)
        {
            std::vector<juce::juce_wchar> buf (v.size() + 1, (juce::juce_wchar) 0);

            for (size_t k = 0; k < v.size(); ++k)
                buf[k] = (juce::juce_wchar) v[k];

            return juce::String (juce::CharPointer_UTF32 (buf.data()), juce::CharPointer_UTF32 (buf.data() + v.size()));
        }

        bool isSpace (char32_t c) { return c == U' ' || c == U'\t' || c == U'\n' || c == U'\r'; }
        bool isDigit (char32_t c) { return c >= U'0' && c <= U'9'; }
        bool isAsciiPunct (char32_t c) { return (c >= 33 && c <= 47) || (c >= 58 && c <= 64) || (c >= 91 && c <= 96) || (c >= 123 && c <= 126); }

        bool isWordChar (char32_t c)
        {
            return c > 127 || isDigit (c) || (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z');
        }

        bool isBlank (V l)
        {
            return std::all_of (l.begin(), l.end(), [] (char32_t c) { return isSpace (c); });
        }

        V trimmed (V v)
        {
            while (! v.empty() && isSpace (v.front()))
                v.remove_prefix (1);

            while (! v.empty() && isSpace (v.back()))
                v.remove_suffix (1);

            return v;
        }

        V trimLeft (V v)
        {
            while (! v.empty() && isSpace (v.front()))
                v.remove_prefix (1);

            return v;
        }

        int leadingSpaces (V l)
        {
            int n = 0;

            while ((size_t) n < l.size() && l[(size_t) n] == U' ')
                ++n;

            return n;
        }

        // ------------------------------------------------------------------------------------------------- inlines

        class Inlines
        {
        public:
            Inlines (const Ctx& c, V text, int d, bool inLinkText) : ctx (c), s (text), n ((int) text.size()), depth (d), inLink (inLinkText) {}

            std::vector<MdInline> parse()
            {
                int i = 0;

                while (i < n)
                {
                    const auto c = at (i);

                    if (c == U'\\')
                        i = escape (i);
                    else if (c == U'\n')
                        i = newline (i);
                    else if (c == U'`')
                        i = codeSpan (i);
                    else if (c == U'*' || c == U'_')
                        i = emphasis (i);
                    else if (c == U'~' && ctx.gfm)
                        i = strike (i);
                    else if (c == U'[' || (c == U'!' && at (i + 1) == U'['))
                        i = bracket (i);
                    else if (c == U'h' && ctx.gfm && ! inLink)
                        i = autolink (i);
                    else if (c == U'$' && ctx.math && at (i + 1) == U'$')
                        i = math (i);
                    else
                    {
                        plain.push_back (c);
                        ++i;
                    }
                }

                flush();
                return std::move (out);
            }

        private:
            const Ctx& ctx;
            V s;
            int n;
            int depth;
            bool inLink;
            std::vector<MdInline> out;
            U plain;
            std::map<std::pair<int, int>, int> failFrom; // (construct, run length) -> first start at which a scan already failed
            std::vector<int> closeOf;                    // `[` index -> matching `]` index, built on first use
            std::vector<int> parenClose;                 // `(` index -> matching `)` index on the same line, built with closeOf
            bool bracketsBuilt = false;

            char32_t at (int i) const { return i >= 0 && i < n ? s[(size_t) i] : (char32_t) 0; }
            V sub (int from, int to) const { return s.substr ((size_t) from, (size_t) std::max (0, to - from)); }

            void flush()
            {
                if (plain.empty())
                    return;

                if (! out.empty() && out.back().kind == MdInline::Kind::text)
                    out.back().text += fromU (plain);
                else
                    out.push_back (textNode (plain));

                plain.clear();
            }

            static MdInline textNode (V v)
            {
                MdInline t;
                t.kind = MdInline::Kind::text;
                t.text = fromU (v);
                return t;
            }

            void push (MdInline&& node)
            {
                flush();
                out.push_back (std::move (node));
            }

            int runLength (int i, char32_t ch) const
            {
                int k = i;

                while (at (k) == ch)
                    ++k;

                return k - i;
            }

            bool alreadyFailed (int construct, int len, int from) const
            {
                const auto it = failFrom.find ({ construct, len });
                return it != failFrom.end() && from >= it->second;
            }

            void noteFailure (int construct, int len, int from)
            {
                auto it = failFrom.find ({ construct, len });

                if (it == failFrom.end())
                    failFrom[{ construct, len }] = from;
                else
                    it->second = std::min (it->second, from);
            }

            int escape (int i)
            {
                const auto next = at (i + 1);

                if (next == U'\n')
                {
                    plain.push_back (U'\n'); // a backslash at the end of a line is a hard break
                    return i + 2;
                }

                if (isAsciiPunct (next))
                {
                    plain.push_back (next);
                    return i + 2;
                }

                plain.push_back (U'\\');
                return i + 1;
            }

            int newline (int i)
            {
                size_t spaces = 0;

                while (spaces < plain.size() && plain[plain.size() - 1 - spaces] == U' ')
                    ++spaces;

                const bool hard = spaces >= 2 || ctx.hardNewlines;
                plain.resize (plain.size() - spaces);
                plain.push_back (hard ? U'\n' : U' ');
                return i + 1;
            }

            int codeSpan (int i)
            {
                const int len = runLength (i, U'`');

                if (! alreadyFailed (0, len, i))
                {
                    for (int j = i + len; j < n;)
                    {
                        if (at (j) != U'`')
                        {
                            ++j;
                            continue;
                        }

                        const int m = runLength (j, U'`');

                        if (m == len)
                        {
                            U content (sub (i + len, j));
                            std::replace (content.begin(), content.end(), U'\n', U' ');

                            if (content.size() >= 2 && content.front() == U' ' && content.back() == U' ' && ! isBlank (content))
                                content = content.substr (1, content.size() - 2);

                            MdInline code;
                            code.kind = MdInline::Kind::code;
                            code.text = fromU (content);
                            push (std::move (code));
                            return j + m;
                        }

                        j += m;
                    }

                    noteFailure (0, len, i);
                }

                plain.append (sub (i, i + len));
                return i + len;
            }

            int emphasis (int i)
            {
                const auto ch = at (i);
                const int len = runLength (i, ch);
                const auto after = at (i + len);
                const bool leftFlanking = after != 0 && ! isSpace (after) && (ch != U'_' || ! isWordChar (at (i - 1)));
                const int construct = ch == U'*' ? 1 : 2;

                if (len > 3 || ! leftFlanking || depth >= maxInlineDepth || alreadyFailed (construct, len, i))
                {
                    plain.append (sub (i, i + len));
                    return i + len;
                }

                const int closer = findCloser (i + len, ch, len);

                if (closer < 0)
                {
                    noteFailure (construct, len, i);
                    plain.append (sub (i, i + len));
                    return i + len;
                }

                auto content = Inlines (ctx, sub (i + len, closer), depth + 1, inLink).parse();
                MdInline node;

                if (len == 3)
                {
                    MdInline inner;
                    inner.kind = MdInline::Kind::emphasis;
                    inner.children = std::move (content);
                    node.kind = MdInline::Kind::strong;
                    node.children.push_back (std::move (inner));
                }
                else
                {
                    node.kind = len == 1 ? MdInline::Kind::emphasis : MdInline::Kind::strong;
                    node.children = std::move (content);
                }

                push (std::move (node));
                return closer + len;
            }

            /** The next run of exactly `len` of `ch` that is right-flanking (not after a space), or -1. */
            int findCloser (int from, char32_t ch, int len) const
            {
                for (int j = from; j < n;)
                {
                    if (at (j) == U'\\')
                    {
                        j += 2;
                        continue;
                    }

                    if (at (j) != ch)
                    {
                        ++j;
                        continue;
                    }

                    const int m = runLength (j, ch);

                    if (m == len && j > from && ! isSpace (at (j - 1)) && (ch != U'_' || ! isWordChar (at (j + m))))
                        return j;

                    j += m;
                }

                return -1;
            }

            int strike (int i)
            {
                const int len = runLength (i, U'~');
                const auto after = at (i + len);

                // Only `~~`: a single tilde, or a longer run, stays literal (research 14.1, singleTilde: false).
                if (len != 2 || after == 0 || isSpace (after) || depth >= maxInlineDepth || alreadyFailed (3, 2, i))
                {
                    plain.append (sub (i, i + len));
                    return i + len;
                }

                const int closer = findCloser (i + len, U'~', 2);

                if (closer < 0)
                {
                    noteFailure (3, 2, i);
                    plain.append (sub (i, i + len));
                    return i + len;
                }

                MdInline node;
                node.kind = MdInline::Kind::strike;
                node.children = Inlines (ctx, sub (i + len, closer), depth + 1, inLink).parse();
                push (std::move (node));
                return closer + len;
            }

            void buildBrackets()
            {
                bracketsBuilt = true;
                closeOf.assign ((size_t) n, -1);
                parenClose.assign ((size_t) n, -1);
                std::vector<int> open, parens;

                for (int j = 0; j < n; ++j)
                {
                    const auto c = at (j);

                    if (c == U'\\')
                        ++j;
                    else if (c == U'[')
                        open.push_back (j);
                    else if (c == U']' && ! open.empty())
                    {
                        closeOf[(size_t) open.back()] = j;
                        open.pop_back();
                    }
                    else if (c == U'\n')
                        parens.clear(); // a destination does not span lines
                    else if (c == U'(')
                        parens.push_back (j);
                    else if (c == U')' && ! parens.empty())
                    {
                        parenClose[(size_t) parens.back()] = j;
                        parens.pop_back();
                    }
                }
            }

            /** `[text](dest)` or `![alt](src)` at `i`, or a `[1][2]` citation, else a literal bracket. */
            int bracket (int i)
            {
                const bool image = at (i) == U'!';
                const int open = image ? i + 1 : i;

                if (! inLink && depth < maxInlineDepth)
                {
                    if (! bracketsBuilt)
                        buildBrackets();

                    const int close = closeOf[(size_t) open];

                    if (close >= 0 && at (close + 1) == U'(')
                    {
                        const int dest = parenClose[(size_t) (close + 1)];

                        if (dest >= 0 && dest - (close + 2) < maxDestinationLength)
                        {
                            MdInline node;
                            node.kind = MdInline::Kind::link;
                            node.href = destinationOf (sub (close + 2, dest));
                            node.children = Inlines (ctx, sub (open + 1, close), depth + 1, true).parse();
                            push (std::move (node));
                            return dest + 1;
                        }
                    }
                }

                if (! image && ctx.citations)
                    if (const auto next = citation (i); next > i)
                        return next;

                plain.push_back (at (i));
                return i + 1;
            }

            static juce::String destinationOf (V raw)
            {
                raw = trimmed (raw);

                if (! raw.empty() && raw.front() == U'<')
                {
                    const auto end = raw.find (U'>');
                    return fromU (raw.substr (1, end == V::npos ? raw.size() - 1 : end - 1));
                }

                const auto space = std::find_if (raw.begin(), raw.end(), [] (char32_t c) { return isSpace (c); });
                U dest (raw.substr (0, (size_t) (space - raw.begin()))); // anything after whitespace is the optional title
                U unescaped;

                for (size_t k = 0; k < dest.size(); ++k)
                {
                    if (dest[k] == U'\\' && k + 1 < dest.size() && isAsciiPunct (dest[k + 1]))
                        ++k;

                    unescaped.push_back (dest[k]);
                }

                return fromU (unescaped);
            }

            /** One or more `[n]` with optional whitespace between: the remarkCitations pattern `(\[\d+\]\s*)+`. */
            int citation (int i)
            {
                int j = i;
                juce::StringArray numbers;

                while (at (j) == U'[')
                {
                    int k = j + 1;

                    while (isDigit (at (k)))
                        ++k;

                    if (k == j + 1 || at (k) != U']')
                        break;

                    numbers.add (fromU (sub (j + 1, k)));
                    j = k + 1;

                    while (isSpace (at (j)))
                        ++j;
                }

                if (numbers.isEmpty())
                    return i;

                MdInline node;
                node.kind = MdInline::Kind::citation;
                node.text = fromU (trimmed (sub (i, j)));
                node.href = numbers.joinIntoString (",");
                push (std::move (node));
                return j;
            }

            int autolink (int i)
            {
                static constexpr std::u32string_view http = U"http://", https = U"https://";
                const auto rest = s.substr ((size_t) i);
                const size_t scheme = rest.starts_with (https) ? https.size() : rest.starts_with (http) ? http.size() : 0;
                const auto before = at (i - 1);

                if (scheme == 0 || rest.size() <= scheme || (i > 0 && ! isSpace (before) && before != U'(' && before != U'*' && before != U'_' && before != U'~'))
                {
                    plain.push_back (U'h');
                    return i + 1;
                }

                size_t end = 0;

                while (end < rest.size() && ! isSpace (rest[end]) && rest[end] != U'<')
                    ++end;

                while (end > scheme)
                {
                    const auto last = rest[end - 1];
                    const auto url = rest.substr (0, end);
                    const bool unbalanced = last == U')' && std::count (url.begin(), url.end(), U')') > std::count (url.begin(), url.end(), U'(');

                    if (last == U'?' || last == U'!' || last == U'.' || last == U',' || last == U':' || last == U';' || last == U'*'
                        || last == U'_' || last == U'~' || last == U'\'' || last == U'"' || unbalanced)
                        --end;
                    else
                        break;
                }

                if (end <= scheme)
                {
                    plain.push_back (U'h');
                    return i + 1;
                }

                MdInline node;
                node.kind = MdInline::Kind::link;
                node.href = fromU (rest.substr (0, end));
                node.children.push_back (textNode (rest.substr (0, end)));
                push (std::move (node));
                return i + (int) end;
            }

            int math (int i)
            {
                if (! alreadyFailed (4, 2, i))
                {
                    for (int j = i + 2; j + 1 < n; ++j)
                    {
                        if (at (j) == U'$' && at (j + 1) == U'$' && j > i + 2)
                        {
                            MdInline node;
                            node.kind = MdInline::Kind::math;
                            node.text = fromU (sub (i + 2, j));
                            push (std::move (node));
                            return j + 2;
                        }
                    }

                    noteFailure (4, 2, i);
                }

                plain.append (U"$$");
                return i + 2;
            }
        };

        std::vector<MdInline> parseInlines (const Ctx& ctx, V text)
        {
            return Inlines (ctx, text, 0, false).parse();
        }
    }
}
