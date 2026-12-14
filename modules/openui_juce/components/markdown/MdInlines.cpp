#include "MdParse.h"

#include <algorithm>
#include <climits>
#include <list>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

// The parser works on UTF-32 text (std::u32string) because juce::String indexing walks UTF-8 and would make every
// scan quadratic. Every scan that can fail on an open construct is bounded or remembers its failure, so a hostile
// document (twenty thousand unclosed `*`, `[`, backticks) stays linear-ish. Nothing here throws on its own; the one
// try/catch is parseMarkdown's guard for std::bad_alloc.

namespace openui::render::markdown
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

        bool isAlnum (char32_t c) { return isDigit (c) || (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z'); }

        /** Characters an email local part may use (GFM extended autolinks). */
        bool isLocalChar (char32_t c) { return isAlnum (c) || c == U'.' || c == U'_' || c == U'+' || c == U'-'; }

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

        /** One piece of the inline run being built. A delimiter run (`*`, `_`, `~~`) stays an item until emphasis is resolved. */
        struct Item
        {
            MdInline node;
            bool delim = false;
            char32_t ch = 0;
            int count = 0; // delimiter characters still unmatched
            int orig = 0;  // length of the run as written (the "rule of three" uses it)
            bool canOpen = false, canClose = false;
            int height = 0; // how many wrappers deep the node already is
            long seq = 0;
        };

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
                    else if (c == U'*' || c == U'_' || (c == U'~' && ctx.gfm))
                        i = delimiter (i);
                    else if (c == U'[' || (c == U'!' && at (i + 1) == U'['))
                        i = bracket (i);
                    else if (int linkEnd = 0; ctx.gfm && ! inLink && isLocalChar (c) && autolink (i, linkEnd))
                        i = linkEnd;
                    else if (c == U'$' && ctx.math && at (i + 1) == U'$')
                        i = math (i);
                    else
                    {
                        plain.push_back (c);
                        ++i;
                    }
                }

                flush();
                resolveEmphasis();
                return finish();
            }

        private:
            const Ctx& ctx;
            V s;
            int n;
            int depth;
            bool inLink;
            std::list<Item> items;
            long seqCounter = 0;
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

                if (! items.empty() && ! items.back().delim && items.back().node.kind == MdInline::Kind::text)
                    items.back().node.text += fromU (plain);
                else
                {
                    Item t;
                    t.node = textNode (plain);
                    items.push_back (std::move (t));
                }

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
                Item it;
                it.node = std::move (node);
                items.push_back (std::move (it));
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

            // ---- emphasis: the CommonMark delimiter-stack algorithm (spec 6.2), `~~` strike on the same stack ----

            static bool isWs (char32_t c) { return c == 0 || isSpace (c); }
            static bool isPunct (char32_t c) { return c != 0 && isAsciiPunct (c); }

            int delimiter (int i)
            {
                const auto ch = at (i);
                const int len = runLength (i, ch);
                const auto before = at (i - 1), after = at (i + len);
                const bool left = ! isWs (after) && (! isPunct (after) || isWs (before) || isPunct (before));
                const bool right = ! isWs (before) && (! isPunct (before) || isWs (after) || isPunct (after));
                Item d;
                d.canOpen = ch == U'_' ? left && (! right || isPunct (before)) : left;
                d.canClose = ch == U'_' ? right && (! left || isPunct (after)) : right;

                // Only `~~` is strike: a single tilde or a longer run stays literal (research 14.1, singleTilde: false).
                if ((ch == U'~' && len != 2) || (! d.canOpen && ! d.canClose))
                {
                    plain.append (sub (i, i + len));
                    return i + len;
                }

                flush();
                d.delim = true;
                d.ch = ch;
                d.count = d.orig = len;
                d.seq = ++seqCounter;
                items.push_back (std::move (d));
                return i + len;
            }

            /** Joins neighbouring text nodes and drops empty ones. Joins once per run: appending piece by piece is quadratic. */
            static std::vector<MdInline> merged (std::vector<MdInline>&& in)
            {
                std::vector<MdInline> result;
                juce::StringArray pending;

                const auto flushText = [&]
                {
                    if (pending.isEmpty())
                        return;

                    MdInline t;
                    t.text = pending.joinIntoString ({});
                    pending.clear();

                    if (t.text.isNotEmpty())
                        result.push_back (std::move (t));
                };

                for (auto& n : in)
                {
                    if (n.kind == MdInline::Kind::text)
                        pending.add (n.text);
                    else
                    {
                        flushText();
                        result.push_back (std::move (n));
                    }
                }

                flushText();
                return result;
            }

            /** An unmatched delimiter run is plain text. */
            static void settle (Item& x)
            {
                if (x.delim)
                {
                    x.node = MdInline();
                    x.node.text = fromU (U ((size_t) x.count, x.ch));
                    x.delim = false;
                }
            }

            void resolveEmphasis()
            {
                struct Open { std::list<Item>::iterator it; int heightAbove; };
                std::vector<Open> stack;
                std::map<std::tuple<char32_t, bool, int>, long> bottom; // closers of this kind skip openers at or below this seq

                for (auto cur = items.begin(); cur != items.end();)
                {
                    if (! cur->delim)
                    {
                        ++cur;
                        continue;
                    }

                    bool consumed = false;

                    while (cur->canClose && cur->count > 0)
                    {
                        const auto key = std::make_tuple (cur->ch, cur->canOpen, cur->orig % 3);
                        const auto floorIt = bottom.find (key);
                        const long floorSeq = floorIt == bottom.end() ? 0 : floorIt->second;
                        int found = -1;

                        for (int k = (int) stack.size() - 1; k >= 0 && stack[(size_t) k].it->seq > floorSeq; --k)
                        {
                            const auto& op = *stack[(size_t) k].it;

                            if (op.ch != cur->ch)
                                continue;

                            if (op.ch != U'~' && (cur->canOpen || op.canClose) && (op.orig + cur->orig) % 3 == 0 && ! (op.orig % 3 == 0 && cur->orig % 3 == 0))
                                continue;

                            found = k;
                            break;
                        }

                        int inner = 0;

                        if (found >= 0)
                        {
                            for (size_t k = (size_t) found; k < stack.size(); ++k)
                                inner = std::max (inner, stack[k].heightAbove);

                            if (depth + inner + 1 > maxInlineDepth)
                                found = -1; // too deep to wrap: stays literal
                        }

                        if (found < 0)
                        {
                            bottom[key] = stack.empty() ? 0 : stack.back().it->seq;
                            break;
                        }

                        const auto opIt = stack[(size_t) found].it;
                        const int use = cur->ch == U'~' ? 2 : (opIt->count >= 2 && cur->count >= 2 ? 2 : 1);

                        Item wrapper;
                        wrapper.node.kind = cur->ch == U'~' ? MdInline::Kind::strike : (use == 2 ? MdInline::Kind::strong : MdInline::Kind::emphasis);
                        wrapper.height = inner + 1;

                        std::vector<MdInline> inside;

                        for (auto it = std::next (opIt); it != cur; it = items.erase (it))
                        {
                            settle (*it);
                            inside.push_back (std::move (it->node));
                        }

                        wrapper.node.children = merged (std::move (inside));

                        items.insert (cur, std::move (wrapper));
                        opIt->count -= use;
                        cur->count -= use;
                        stack.resize ((size_t) found + 1);
                        stack.back().heightAbove = inner + 1;

                        if (opIt->count == 0)
                        {
                            const int h = stack.back().heightAbove;
                            stack.pop_back();

                            if (! stack.empty())
                                stack.back().heightAbove = std::max (stack.back().heightAbove, h);

                            items.erase (opIt);
                        }

                        if (cur->count == 0)
                        {
                            cur = items.erase (cur);
                            consumed = true;
                            break;
                        }
                    }

                    if (consumed)
                        continue;

                    if (cur->canOpen && cur->count > 0)
                        stack.push_back ({ cur, 0 });

                    ++cur;
                }
            }

            std::vector<MdInline> finish()
            {
                std::vector<MdInline> all;
                all.reserve (items.size());

                for (auto& x : items)
                {
                    settle (x);
                    all.push_back (std::move (x.node));
                }

                return merged (std::move (all));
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

                // `[1](dest` is a link still being written, not a citation chip followed by text.
                int lastClose = j - 1;

                while (lastClose > i && at (lastClose) != U']')
                    --lastClose;

                if (at (lastClose + 1) == U'(')
                    return i;

                MdInline node;
                node.kind = MdInline::Kind::citation;
                node.text = fromU (trimmed (sub (i, j)));
                node.href = numbers.joinIntoString (",");
                push (std::move (node));
                return j;
            }

            /** Trailing punctuation and unbalanced `)` are not part of an autolink (GFM 6.9). Counts parentheses once. */
            static size_t trimUrl (V rest, size_t end, size_t floor)
            {
                long open = std::count (rest.begin(), rest.begin() + (long) end, U'(');
                long close = std::count (rest.begin(), rest.begin() + (long) end, U')');

                while (end > floor)
                {
                    const auto last = rest[end - 1];

                    if (last == U')' && close > open)
                    {
                        --close;
                        --end;
                    }
                    else if (last == U'?' || last == U'!' || last == U'.' || last == U',' || last == U':' || last == U';' || last == U'*'
                             || last == U'_' || last == U'~' || last == U'\'' || last == U'"')
                        --end;
                    else
                        break;
                }

                return end;
            }

            void pushLink (V text, const juce::String& href)
            {
                MdInline node;
                node.kind = MdInline::Kind::link;
                node.href = href;
                node.children.push_back (textNode (text));
                push (std::move (node));
            }

            /** `http(s)://...`, `www....` or an email address at `i`, when it starts at a boundary and is whole enough to link. */
            bool autolink (int i, int& next)
            {
                const auto before = at (i - 1);
                const auto rest = s.substr ((size_t) i);
                const bool boundary = i == 0 || isSpace (before) || before == U'(' || before == U'*' || before == U'_' || before == U'~';

                if (boundary)
                {
                    static constexpr std::u32string_view http = U"http://", https = U"https://", www = U"www.";
                    const size_t scheme = rest.starts_with (https) ? https.size() : rest.starts_with (http) ? http.size() : 0;
                    const bool isWww = scheme == 0 && rest.starts_with (www);
                    const size_t prefix = scheme != 0 ? scheme : isWww ? www.size() : 0;

                    if (prefix != 0 && rest.size() > prefix)
                    {
                        size_t end = 0;

                        while (end < rest.size() && ! isSpace (rest[end]) && rest[end] != U'<')
                            ++end;

                        end = trimUrl (rest, end, prefix);

                        if (end > prefix)
                        {
                            const auto text = rest.substr (0, end);
                            pushLink (text, (isWww ? juce::String ("http://") : juce::String()) + fromU (text));
                            next = i + (int) end;
                            return true;
                        }
                    }
                }

                // An email: a local part that starts here (the previous character is not part of one), `@`, a dotted domain.
                if (! isLocalChar (before) && before != U'/')
                {
                    size_t local = 0;

                    while (local < rest.size() && isLocalChar (rest[local]))
                        ++local;

                    if (local > 0 && local < rest.size() && rest[local] == U'@')
                    {
                        size_t end = local + 1;

                        while (end < rest.size() && (isAlnum (rest[end]) || rest[end] == U'.' || rest[end] == U'-' || rest[end] == U'_'))
                            ++end;

                        while (end > local + 1 && rest[end - 1] == U'.')
                            --end;

                        const auto domain = rest.substr (local + 1, end - local - 1);
                        const bool ok = ! domain.empty() && domain.front() != U'.' && domain.find (U'.') != V::npos
                                        && domain.back() != U'-' && domain.back() != U'_' && domain.find (U"..") == V::npos;

                        if (ok)
                        {
                            const auto text = rest.substr (0, end);
                            pushLink (text, "mailto:" + fromU (text));
                            next = i + (int) end;
                            return true;
                        }
                    }
                }

                return false;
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
