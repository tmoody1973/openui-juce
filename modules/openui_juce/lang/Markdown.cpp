#include "Markdown.h"

#include <algorithm>
#include <list>
#include <map>

// The block phase follows the CommonMark 0.31 line rules (spec.commonmark.org/0.31.2, sections 4 and 5) and the
// GFM table and task-item extensions; the inline phase is the spec's delimiter algorithm (section 6.2 and
// appendix A "process emphasis"). All work is on UTF-32 text, so indexing is constant time and every prefix of
// a long reply parses in linear time.

namespace openui::lang
{
    namespace
    {
        using MdText = std::u32string;

        MdText mdToText (const juce::String& s)
        {
            MdText out;
            out.reserve ((size_t) s.length());

            for (auto p = s.getCharPointer(); ! p.isEmpty();)
                out.push_back ((char32_t) p.getAndAdvance());

            return out;
        }

        juce::String mdToString (const MdText& t)
        {
            static_assert (sizeof (juce::CharPointer_UTF32::CharType) == sizeof (char32_t));
            const auto* start = reinterpret_cast<const juce::CharPointer_UTF32::CharType*> (t.data());
            return { juce::CharPointer_UTF32 (start), juce::CharPointer_UTF32 (start + t.size()) };
        }

        MdBlock mdBlock (MdBlock::Kind kind)
        {
            MdBlock b;
            b.kind = kind;
            return b;
        }

        bool mdIsSpace (char32_t c)        { return c == U' ' || c == U'\t'; }
        bool mdIsAsciiPunct (char32_t c)   { return (c >= 33 && c <= 47) || (c >= 58 && c <= 64) || (c >= 91 && c <= 96) || (c >= 123 && c <= 126); }
        bool mdIsWhitespace (char32_t c)   { return c == 0 || juce::CharacterFunctions::isWhitespace ((juce::juce_wchar) c) || c == 0xa0; }

        /** Unicode punctuation, near enough: ASCII punctuation, and any other non-letter, non-digit, non-space character. */
        bool mdIsPunct (char32_t c)
        {
            if (c < 128)
                return mdIsAsciiPunct (c);

            return ! mdIsWhitespace (c) && ! juce::CharacterFunctions::isLetterOrDigit ((juce::juce_wchar) c);
        }

        int mdIndent (const MdText& line)
        {
            int n = 0;

            while ((size_t) n < line.size() && line[(size_t) n] == U' ')
                ++n;

            return n;
        }

        bool mdBlank (const MdText& line)
        {
            return std::all_of (line.begin(), line.end(), mdIsSpace);
        }

        MdText mdTrim (const MdText& t)
        {
            size_t a = 0, b = t.size();

            while (a < b && mdIsSpace (t[a]))      ++a;
            while (b > a && mdIsSpace (t[b - 1]))  --b;

            return t.substr (a, b - a);
        }

        MdText mdTrimStart (const MdText& t)
        {
            size_t a = 0;

            while (a < t.size() && mdIsSpace (t[a]))
                ++a;

            return t.substr (a);
        }

        /** Drops `n` columns of leading spaces (fewer when the line has fewer). */
        MdText mdStripIndent (const MdText& line, int n)
        {
            size_t i = 0;

            while (i < line.size() && (int) i < n && line[i] == U' ')
                ++i;

            return line.substr (i);
        }

        /** Line endings normalised, NUL replaced, tabs in leading whitespace expanded to 4-column stops. */
        std::vector<MdText> mdLines (const MdText& source)
        {
            std::vector<MdText> lines;
            MdText current;
            bool leading = true;

            for (size_t i = 0; i < source.size(); ++i)
            {
                auto c = source[i];

                if (c == U'\r' || c == U'\n')
                {
                    if (c == U'\r' && i + 1 < source.size() && source[i + 1] == U'\n')
                        ++i;

                    lines.push_back (std::move (current));
                    current.clear();
                    leading = true;
                    continue;
                }

                if (c == 0)
                    c = 0xfffd;

                if (c == U'\t' && leading)
                {
                    current.append ((size_t) (4 - (int) current.size() % 4), U' ');
                    continue;
                }

                leading = leading && c == U' ';
                current.push_back (c);
            }

            lines.push_back (std::move (current));
            return lines;
        }

        //==============================================================================================================
        // Block starts (CommonMark 4.1-4.5, 5.1-5.2; GFM 4.10).

        struct MdFence
        {
            char32_t ch = 0;
            int length = 0, indent = 0;
            MdText info;
        };

        bool mdFenceOpen (const MdText& line, MdFence& f)
        {
            const auto indent = mdIndent (line);

            if (indent > 3 || (size_t) indent >= line.size())
                return false;

            const auto ch = line[(size_t) indent];

            if (ch != U'`' && ch != U'~')
                return false;

            size_t i = (size_t) indent;

            while (i < line.size() && line[i] == ch)
                ++i;

            const auto length = (int) (i - (size_t) indent);

            if (length < 3)
                return false;

            const auto info = mdTrim (line.substr (i));

            if (ch == U'`' && info.find (U'`') != MdText::npos)
                return false;

            f = { ch, length, indent, info };
            return true;
        }

        bool mdFenceClose (const MdText& line, const MdFence& f)
        {
            const auto indent = mdIndent (line);

            if (indent > 3)
                return false;

            size_t i = (size_t) indent;

            while (i < line.size() && line[i] == f.ch)
                ++i;

            return (int) (i - (size_t) indent) >= f.length && mdBlank (line.substr (i));
        }

        /** remark-math flow: a line of `$$` (two or more) and nothing else. remark-math also takes a meta after the
            run (`$$x`); that is left out, so a `$$x$$` that is still streaming stays plain text, not a block. */
        bool mdMathOpen (const MdText& line, int& length)
        {
            const auto indent = mdIndent (line);

            if (indent > 3)
                return false;

            size_t i = (size_t) indent;

            while (i < line.size() && line[i] == U'$')
                ++i;

            length = (int) (i - (size_t) indent);
            return length >= 2 && mdBlank (line.substr (i));
        }

        bool mdMathClose (const MdText& line, int length)
        {
            const auto t = mdTrim (line);
            return (int) t.size() >= length && std::all_of (t.begin(), t.end(), [] (char32_t c) { return c == U'$'; });
        }

        bool mdAtxHeading (const MdText& line, int& level, MdText& content)
        {
            const auto indent = mdIndent (line);

            if (indent > 3)
                return false;

            size_t i = (size_t) indent;

            while (i < line.size() && line[i] == U'#')
                ++i;

            level = (int) (i - (size_t) indent);

            if (level < 1 || level > 6 || (i < line.size() && ! mdIsSpace (line[i])))
                return false;

            content = mdTrim (line.substr (i));

            // An optional closing run of '#', preceded by a space (or the whole content).
            auto end = content.size();

            while (end > 0 && content[end - 1] == U'#')
                --end;

            if (end == 0)
                content.clear();
            else if (end < content.size() && mdIsSpace (content[end - 1]))
                content = mdTrim (content.substr (0, end));

            return true;
        }

        bool mdThematicBreak (const MdText& line)
        {
            if (mdIndent (line) > 3)
                return false;

            char32_t ch = 0;
            int count = 0;

            for (auto c : line)
            {
                if (mdIsSpace (c))
                    continue;

                if (ch == 0 && (c == U'*' || c == U'-' || c == U'_'))
                    ch = c;

                if (c != ch)
                    return false;

                ++count;
            }

            return count >= 3;
        }

        bool mdSetextUnderline (const MdText& line, int& level)
        {
            if (mdIndent (line) > 3)
                return false;

            const auto t = mdTrim (line);

            if (t.empty() || (t[0] != U'=' && t[0] != U'-'))
                return false;

            if (! std::all_of (t.begin(), t.end(), [&] (char32_t c) { return c == t[0]; }))
                return false;

            level = t[0] == U'=' ? 1 : 2;
            return true;
        }

        bool mdQuoteStart (const MdText& line)
        {
            const auto indent = mdIndent (line);
            return indent <= 3 && (size_t) indent < line.size() && line[(size_t) indent] == U'>';
        }

        MdText mdQuoteStrip (const MdText& line)
        {
            auto i = (size_t) mdIndent (line) + 1;

            if (i < line.size() && line[i] == U' ')
                ++i;

            return line.substr (std::min (i, line.size()));
        }

        struct MdMarker
        {
            bool ordered = false;
            char32_t ch = 0;          // bullet: - + *; ordered: . or )
            int number = 0;
            int contentIndent = 0;    // the column the item's content starts at
            bool empty = false;       // nothing after the marker
        };

        bool mdListMarker (const MdText& line, MdMarker& m)
        {
            const auto indent = mdIndent (line);

            if (indent > 3 || (size_t) indent >= line.size())
                return false;

            size_t i = (size_t) indent;
            MdMarker r;

            if (line[i] == U'-' || line[i] == U'+' || line[i] == U'*')
            {
                r.ch = line[i];
                ++i;
            }
            else
            {
                size_t d = i;

                while (d < line.size() && d - i < 9 && line[d] >= U'0' && line[d] <= U'9')
                    r.number = r.number * 10 + (int) (line[d++] - U'0');

                if (d == i || d >= line.size() || (line[d] != U'.' && line[d] != U')'))
                    return false;

                r.ordered = true;
                r.ch = line[d];
                i = d + 1;
            }

            if (i < line.size() && ! mdIsSpace (line[i]))
                return false;

            const auto markerEnd = (int) i;
            int spaces = 0;

            while (i < line.size() && line[i] == U' ')
                ++spaces, ++i;

            r.empty = i >= line.size();
            r.contentIndent = (r.empty || spaces > 4) ? markerEnd + 1 : markerEnd + spaces;
            m = r;
            return true;
        }

        bool mdSameList (const MdMarker& a, const MdMarker& b)  { return a.ordered == b.ordered && a.ch == b.ch; }

        /** Cells of a GFM table row: outer pipes dropped, split at each unescaped pipe, `\|` kept as `|`. */
        std::vector<MdText> mdSplitRow (const MdText& line)
        {
            auto t = mdTrim (line);

            if (! t.empty() && t[0] == U'|')
                t.erase (0, 1);

            if (! t.empty() && t.back() == U'|' && (t.size() < 2 || t[t.size() - 2] != U'\\'))
                t.pop_back();

            std::vector<MdText> cells (1);

            for (size_t i = 0; i < t.size(); ++i)
            {
                if (t[i] == U'\\' && i + 1 < t.size() && t[i + 1] == U'|')
                {
                    cells.back().push_back (U'|');
                    ++i;
                }
                else if (t[i] == U'|')
                {
                    cells.emplace_back();
                }
                else
                {
                    cells.back().push_back (t[i]);
                }
            }

            for (auto& c : cells)
                c = mdTrim (c);

            return cells;
        }

        bool mdDelimiterRow (const MdText& line, std::vector<MdBlock::Align>& aligns)
        {
            if (mdIndent (line) > 3 || (line.find (U'|') == MdText::npos && line.find (U':') == MdText::npos))
                return false;

            aligns.clear();

            for (const auto& cell : mdSplitRow (line))
            {
                if (cell.empty())
                    return false;

                const bool left = cell.front() == U':', right = cell.back() == U':';
                const auto dashes = cell.substr (left ? 1 : 0, cell.size() - (left ? 1 : 0) - (right ? 1 : 0));

                if (dashes.empty() || ! std::all_of (dashes.begin(), dashes.end(), [] (char32_t c) { return c == U'-'; }))
                    return false;

                aligns.push_back (left && right ? MdBlock::Align::centre
                                  : right       ? MdBlock::Align::right
                                  : left        ? MdBlock::Align::left
                                                : MdBlock::Align::none);
            }

            return ! aligns.empty();
        }

        //==============================================================================================================
        struct MdReference
        {
            MdText destination, title;
        };

        using MdReferences = std::map<MdText, MdReference>;

        /** Link label matching: trimmed, inner whitespace collapsed, case folded (CommonMark 4.7). */
        MdText mdNormaliseLabel (const MdText& label)
        {
            MdText out;
            bool space = false;

            for (auto c : mdTrim (label))
            {
                if (mdIsWhitespace (c))
                {
                    space = true;
                    continue;
                }

                if (space && ! out.empty())
                    out.push_back (U' ');

                space = false;
                out.push_back ((char32_t) juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) c));
            }

            return out;
        }

        //==============================================================================================================
        // Entities and escapes.

        bool mdEntity (const MdText& s, size_t at, MdText& out, size_t& length)
        {
            static const std::map<std::string, char32_t> named {
                { "amp", U'&' }, { "lt", U'<' }, { "gt", U'>' }, { "quot", U'"' }, { "apos", U'\'' }, { "nbsp", 0xa0 },
                { "copy", 0xa9 }, { "reg", 0xae }, { "trade", 0x2122 }, { "hellip", 0x2026 }, { "mdash", 0x2014 },
                { "ndash", 0x2013 }, { "lsquo", 0x2018 }, { "rsquo", 0x2019 }, { "ldquo", 0x201c }, { "rdquo", 0x201d },
                { "bull", 0x2022 }, { "middot", 0xb7 }, { "times", 0xd7 }, { "divide", 0xf7 }, { "deg", 0xb0 },
                { "plusmn", 0xb1 }, { "euro", 0x20ac }, { "pound", 0xa3 }, { "yen", 0xa5 }, { "cent", 0xa2 },
                { "sect", 0xa7 }, { "para", 0xb6 }, { "laquo", 0xab }, { "raquo", 0xbb }, { "larr", 0x2190 },
                { "rarr", 0x2192 }, { "uarr", 0x2191 }, { "darr", 0x2193 }, { "le", 0x2264 }, { "ge", 0x2265 },
                { "ne", 0x2260 }, { "infin", 0x221e }, { "micro", 0xb5 }, { "frac12", 0xbd }, { "frac14", 0xbc },
                { "frac34", 0xbe }
            };

            if (at >= s.size() || s[at] != U'&')
                return false;

            const auto semi = s.find (U';', at + 1);

            if (semi == MdText::npos || semi - at > 33 || semi == at + 1)
                return false;

            const auto body = s.substr (at + 1, semi - at - 1);
            char32_t value = 0;

            if (body[0] == U'#')
            {
                const bool hex = body.size() > 1 && (body[1] == U'x' || body[1] == U'X');
                const auto digits = body.substr (hex ? 2 : 1);

                if (digits.empty() || digits.size() > (hex ? 6u : 7u))
                    return false;

                uint32_t n = 0;

                for (auto c : digits)
                {
                    const auto d = juce::CharacterFunctions::getHexDigitValue ((juce::juce_wchar) c);

                    if (d < 0 || (! hex && d > 9))
                        return false;

                    n = n * (hex ? 16u : 10u) + (uint32_t) d;
                }

                value = (n == 0 || n > 0x10ffff || (n >= 0xd800 && n <= 0xdfff)) ? 0xfffd : (char32_t) n;
            }
            else
            {
                std::string name;

                for (auto c : body)
                {
                    if (c > 127 || ! juce::CharacterFunctions::isLetterOrDigit ((juce::juce_wchar) c))
                        return false;

                    name.push_back ((char) c);
                }

                const auto found = named.find (name);

                if (found == named.end())
                    return false;

                value = found->second;
            }

            out.push_back (value);
            length = semi - at + 1;
            return true;
        }

        /** Backslash escapes and entities resolved: for link destinations, titles and code info strings. */
        MdText mdUnescape (const MdText& s)
        {
            MdText out;

            for (size_t i = 0; i < s.size(); ++i)
            {
                size_t length = 0;

                if (s[i] == U'\\' && i + 1 < s.size() && mdIsAsciiPunct (s[i + 1]))
                    out.push_back (s[++i]);
                else if (mdEntity (s, i, out, length))
                    i += length - 1;
                else
                    out.push_back (s[i]);
            }

            return out;
        }

        //==============================================================================================================
        // Link destination and title (CommonMark 6.3).

        bool mdLinkDestination (const MdText& s, size_t& i, MdText& out)
        {
            if (i < s.size() && s[i] == U'<')
            {
                for (size_t j = i + 1; j < s.size(); ++j)
                {
                    if (s[j] == U'\n' || s[j] == U'<')
                        return false;

                    if (s[j] == U'\\' && j + 1 < s.size() && mdIsAsciiPunct (s[j + 1]))
                    {
                        ++j;
                        continue;
                    }

                    if (s[j] == U'>')
                    {
                        out = mdUnescape (s.substr (i + 1, j - i - 1));
                        i = j + 1;
                        return true;
                    }
                }

                return false;
            }

            int depth = 0;
            size_t j = i;

            for (; j < s.size(); ++j)
            {
                const auto c = s[j];

                if (c == U'\\' && j + 1 < s.size() && mdIsAsciiPunct (s[j + 1]))
                {
                    ++j;
                    continue;
                }

                if (c <= 32 || c == 127)
                    break;

                if (c == U'(')
                {
                    if (++depth > 32)
                        return false;
                }
                else if (c == U')')
                {
                    if (depth == 0)
                        break;

                    --depth;
                }
            }

            if (depth != 0)
                return false;

            out = mdUnescape (s.substr (i, j - i));
            i = j;
            return true;
        }

        bool mdLinkTitle (const MdText& s, size_t& i, MdText& out)
        {
            if (i >= s.size())
                return false;

            const auto open = s[i];
            const auto close = open == U'(' ? U')' : open;

            if (open != U'"' && open != U'\'' && open != U'(')
                return false;

            for (size_t j = i + 1; j < s.size(); ++j)
            {
                if (s[j] == U'\\' && j + 1 < s.size() && mdIsAsciiPunct (s[j + 1]))
                {
                    ++j;
                    continue;
                }

                if (open == U'(' && s[j] == U'(')
                    return false;

                if (s[j] == close)
                {
                    out = mdUnescape (s.substr (i + 1, j - i - 1));
                    i = j + 1;
                    return true;
                }
            }

            return false;
        }

        void mdSkipSpace (const MdText& s, size_t& i, bool allowNewline = true)
        {
            int newlines = 0;

            while (i < s.size() && (mdIsSpace (s[i]) || (allowNewline && s[i] == U'\n' && newlines++ == 0)))
                ++i;
        }

        /** `[label]: destination "title"` at the start of a paragraph's text, on one line. */
        bool mdReferenceDefinition (const MdText& line, MdText& label, MdReference& ref)
        {
            size_t i = (size_t) mdIndent (line);

            if (i > 3 || i >= line.size() || line[i] != U'[')
                return false;

            size_t j = i + 1;

            for (; j < line.size() && line[j] != U']'; ++j)
            {
                if (line[j] == U'[')
                    return false;

                if (line[j] == U'\\' && j + 1 < line.size())
                    ++j;
            }

            if (j >= line.size() || j + 1 >= line.size() || line[j + 1] != U':' || j - i - 1 > 999)
                return false;

            label = mdNormaliseLabel (line.substr (i + 1, j - i - 1));

            if (label.empty())
                return false;

            size_t k = j + 2;
            mdSkipSpace (line, k, false);
            MdText destination, title;

            if (k >= line.size() || ! mdLinkDestination (line, k, destination))
                return false;

            const auto afterDestination = k;
            mdSkipSpace (line, k, false);

            if (k < line.size() && (k == afterDestination || ! mdLinkTitle (line, k, title)))
                return false;

            if (! mdBlank (line.substr (std::min (k, line.size()))))
                return false;

            ref = { destination, title };
            return true;
        }

        //==============================================================================================================
        // Inlines.

        class MdInlineParser
        {
        public:
            MdInlineParser (const MdText& source, MarkdownProfile p, const MdReferences& r)
                : s (source), profile (p), refs (r) {}

            std::vector<MdInline> parse()
            {
                while (pos < s.size())
                    step();

                flushText();
                processEmphasis (0);
                return finish (nodes);
            }

        private:
            struct MdDelimiter
            {
                int id;
                std::list<MdInline>::iterator node;
                char32_t ch;
                int count, original;
                bool canOpen, canClose;
            };

            struct MdBracket
            {
                std::list<MdInline>::iterator node;
                bool image;
                int bottom;          // the id of the last delimiter before this bracket
                size_t labelStart;   // in `s`, just after the '['
                bool active = true;
            };

            bool gfm() const   { return profile != MarkdownProfile::commonMark; }
            bool math() const  { return profile == MarkdownProfile::fullText; }

            char32_t at (size_t i) const  { return i < s.size() ? s[i] : 0; }

            void flushText()
            {
                if (pending.empty())
                    return;

                MdInline t;
                t.text = mdToString (pending);
                nodes.push_back (std::move (t));
                pending.clear();
            }

            std::list<MdInline>::iterator push (MdInline node)
            {
                flushText();
                nodes.push_back (std::move (node));
                return std::prev (nodes.end());
            }

            static MdInline mdText (const MdText& t)
            {
                MdInline n;
                n.text = mdToString (t);
                return n;
            }

            void step()
            {
                const auto c = s[pos];

                if (c == U'\\')                                       { backslash(); return; }
                if (c == U'`')                                        { codeSpan(); return; }
                if (c == U'$' && math() && at (pos + 1) == U'$')      { mathSpan(); return; }
                if (c == U'*' || c == U'_' || (c == U'~' && gfm()))   { delimiterRun(); return; }
                if (c == U'[')                                        { openBracket (false, 1); return; }
                if (c == U'!' && at (pos + 1) == U'[')                { openBracket (true, 2); return; }
                if (c == U']')                                        { closeBracket(); return; }
                if (c == U'<' && autolink())                          return;
                if (c == U'&' && entity())                            return;
                if (c == U'\n')                                       { lineEnding(); return; }
                if (gfm() && autolinkLiteral())                       return;

                pending.push_back (c);
                ++pos;
            }

            void backslash()
            {
                const auto next = at (pos + 1);

                if (next == U'\n')
                {
                    pos += 2;
                    push ({ MdInline::Kind::hardBreak, {}, {}, {} });
                    skipLeadingSpace();
                }
                else if (mdIsAsciiPunct (next))
                {
                    pending.push_back (next);
                    pos += 2;
                }
                else
                {
                    pending.push_back (U'\\');
                    ++pos;
                }
            }

            void skipLeadingSpace()
            {
                while (pos < s.size() && mdIsSpace (s[pos]))
                    ++pos;
            }

            void lineEnding()
            {
                int spaces = 0;

                while (! pending.empty() && pending.back() == U' ')
                {
                    pending.pop_back();
                    ++spaces;
                }

                const bool hard = spaces >= 2 || profile == MarkdownProfile::fullText;
                push ({ hard ? MdInline::Kind::hardBreak : MdInline::Kind::softBreak, {}, {}, {} });
                ++pos;
                skipLeadingSpace();
            }

            size_t runLength (size_t from, char32_t ch) const
            {
                auto j = from;

                while (j < s.size() && s[j] == ch)
                    ++j;

                return j - from;
            }

            /** A code span closes on a run of the same length; otherwise the backticks are text. */
            void codeSpan()
            {
                const auto length = runLength (pos, U'`');

                for (auto j = pos + length; j < s.size();)
                {
                    if (s[j] != U'`')
                    {
                        ++j;
                        continue;
                    }

                    const auto closing = runLength (j, U'`');

                    if (closing == length)
                    {
                        auto content = s.substr (pos + length, j - pos - length);
                        std::replace (content.begin(), content.end(), U'\n', U' ');

                        if (content.size() >= 2 && content.front() == U' ' && content.back() == U' '
                            && ! std::all_of (content.begin(), content.end(), [] (char32_t ch) { return ch == U' '; }))
                            content = content.substr (1, content.size() - 2);

                        push ({ MdInline::Kind::code, mdToString (content), {}, {} });
                        pos = j + closing;
                        return;
                    }

                    j += closing;
                }

                pending.append (length, U'`');
                pos += length;
            }

            /** remark-math text math with singleDollarTextMath false: `$$` runs, closed by a run of the same length. */
            void mathSpan()
            {
                const auto length = runLength (pos, U'$');

                for (auto j = pos + length; j < s.size();)
                {
                    if (s[j] != U'$')
                    {
                        ++j;
                        continue;
                    }

                    const auto closing = runLength (j, U'$');

                    if (closing == length)
                    {
                        auto content = s.substr (pos + length, j - pos - length);
                        std::replace (content.begin(), content.end(), U'\n', U' ');

                        if (content.size() >= 2 && content.front() == U' ' && content.back() == U' ')
                            content = content.substr (1, content.size() - 2);

                        push ({ MdInline::Kind::math, mdToString (content), {}, {} });
                        pos = j + closing;
                        return;
                    }

                    j += closing;
                }

                pending.append (length, U'$');
                pos += length;
            }

            void delimiterRun()
            {
                const auto ch = s[pos];
                const auto length = runLength (pos, ch);
                const auto before = pos == 0 ? U'\n' : s[pos - 1];
                const auto after = pos + length < s.size() ? s[pos + length] : U'\n';

                const bool afterSpace = mdIsWhitespace (after), beforeSpace = mdIsWhitespace (before);
                const bool afterPunct = mdIsPunct (after), beforePunct = mdIsPunct (before);
                const bool left = ! afterSpace && (! afterPunct || beforeSpace || beforePunct);
                const bool right = ! beforeSpace && (! beforePunct || afterSpace || afterPunct);

                bool canOpen = left, canClose = right;

                if (ch == U'_')
                {
                    canOpen = left && (! right || beforePunct);
                    canClose = right && (! left || afterPunct);
                }

                auto node = push (mdText (MdText (length, ch)));
                pos += length;

                if (ch == U'~' && length != 2)
                    return;   // singleTilde false: only a run of exactly two tildes strikes through

                delimiters.push_back ({ ++lastId, node, ch, (int) length, (int) length, canOpen, canClose });
            }

            void openBracket (bool image, size_t length)
            {
                auto node = push (mdText (image ? MdText (U"![") : MdText (U"[")));
                pos += length;
                brackets.push_back ({ node, image, lastId, pos });
            }

            void closeBracket()
            {
                const auto labelEnd = pos;
                ++pos;

                if (brackets.empty())
                {
                    pending.push_back (U']');
                    return;
                }

                auto opener = brackets.back();

                if (! opener.active)
                {
                    brackets.pop_back();
                    pending.push_back (U']');
                    return;
                }

                MdText destination, title;
                auto after = pos;
                bool found = inlineLink (after, destination, title);

                if (! found)
                {
                    after = pos;
                    found = referenceLink (after, opener.labelStart, labelEnd, destination, title);
                }

                if (! found)
                {
                    brackets.pop_back();
                    pending.push_back (U']');
                    return;
                }

                flushText();
                processEmphasis (opener.bottom);

                MdInline link;
                link.kind = opener.image ? MdInline::Kind::image : MdInline::Kind::link;
                link.text = mdToString (destination);
                link.title = mdToString (title);

                std::list<MdInline> inner;
                inner.splice (inner.end(), nodes, std::next (opener.node), nodes.end());
                link.children = finish (inner);

                *opener.node = std::move (link);
                brackets.pop_back();
                pos = after;

                if (! opener.image)
                    for (auto& b : brackets)
                        if (! b.image)
                            b.active = false;   // no link inside a link
            }

            bool inlineLink (size_t& i, MdText& destination, MdText& title)
            {
                if (at (i) != U'(')
                    return false;

                ++i;
                mdSkipSpace (s, i);

                if (at (i) == U')')
                {
                    ++i;
                    return true;
                }

                if (! mdLinkDestination (s, i, destination))
                    return false;

                const auto afterDestination = i;
                mdSkipSpace (s, i);

                if (at (i) != U')')
                {
                    if (i == afterDestination || ! mdLinkTitle (s, i, title))
                        return false;

                    mdSkipSpace (s, i);
                }

                if (at (i) != U')')
                    return false;

                ++i;
                return true;
            }

            bool referenceLink (size_t& i, size_t labelStart, size_t labelEnd, MdText& destination, MdText& title)
            {
                if (refs.empty())
                    return false;

                auto label = s.substr (labelStart, labelEnd - labelStart);

                if (at (i) == U'[')
                {
                    const auto close = s.find (U']', i + 1);

                    if (close != MdText::npos)
                    {
                        const auto written = s.substr (i + 1, close - i - 1);

                        if (! written.empty())
                            label = written;

                        i = close + 1;
                    }
                }

                const auto found = refs.find (mdNormaliseLabel (label));

                if (found == refs.end())
                    return false;

                destination = found->second.destination;
                title = found->second.title;
                return true;
            }

            /** `<scheme:...>` and `<user@host>` (CommonMark 6.5). */
            bool autolink()
            {
                const auto close = s.find (U'>', pos + 1);

                if (close == MdText::npos)
                    return false;

                const auto body = s.substr (pos + 1, close - pos - 1);

                if (body.empty() || std::any_of (body.begin(), body.end(), [] (char32_t c) { return c <= 32 || c == U'<'; }))
                    return false;

                const auto colon = body.find (U':');
                bool uri = colon != MdText::npos && colon >= 2 && colon <= 32 && juce::CharacterFunctions::isLetter ((juce::juce_wchar) body[0]);

                for (size_t k = 1; uri && k < colon; ++k)
                    uri = body[k] < 128 && (juce::CharacterFunctions::isLetterOrDigit ((juce::juce_wchar) body[k]) || body[k] == U'+'
                                            || body[k] == U'.' || body[k] == U'-');

                const auto atSign = body.find (U'@');
                const bool email = ! uri && atSign != MdText::npos && atSign > 0 && atSign + 1 < body.size()
                                   && body.find (U'@', atSign + 1) == MdText::npos && body.find (U'\\') == MdText::npos;

                if (! uri && ! email)
                    return false;

                MdInline link { MdInline::Kind::link, mdToString ((email ? MdText (U"mailto:") : MdText()) + body), {}, { mdText (body) } };
                push (std::move (link));
                pos = close + 1;
                return true;
            }

            bool entity()
            {
                size_t length = 0;

                if (! mdEntity (s, pos, pending, length))
                    return false;

                pos += length;
                return true;
            }

            /** GFM extended autolinks: www., http:// and https://, at the start or after space or `*_~(`. */
            bool autolinkLiteral()
            {
                if (pos > 0)
                {
                    const auto before = s[pos - 1];

                    if (! mdIsWhitespace (before) && before != U'*' && before != U'_' && before != U'~' && before != U'(')
                        return false;
                }

                auto startsWith = [&] (const char32_t* prefix)
                {
                    for (size_t k = 0; prefix[k] != 0; ++k)
                        if (juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) at (pos + k)) != (juce::juce_wchar) prefix[k])
                            return false;

                    return true;
                };

                size_t schemeLength = 0;

                if (startsWith (U"www."))           schemeLength = 0;
                else if (startsWith (U"http://"))   schemeLength = 7;
                else if (startsWith (U"https://"))  schemeLength = 8;
                else                                return false;

                auto end = pos;

                while (end < s.size() && ! mdIsWhitespace (s[end]) && s[end] != U'<')
                    ++end;

                // Trailing punctuation is not part of the link; nor is an unmatched ')'.
                while (end > pos)
                {
                    const auto last = s[end - 1];

                    if (last == U'?' || last == U'!' || last == U'.' || last == U',' || last == U':' || last == U'*'
                        || last == U'_' || last == U'~' || last == U'\'' || last == U'"')
                    {
                        --end;
                        continue;
                    }

                    if (last == U')')
                    {
                        const auto text = s.substr (pos, end - pos);

                        if (std::count (text.begin(), text.end(), U')') > std::count (text.begin(), text.end(), U'('))
                        {
                            --end;
                            continue;
                        }
                    }

                    break;
                }

                const auto prefixLength = schemeLength == 0 ? 4u : schemeLength;

                if (end - pos <= prefixLength)
                    return false;   // the trailing '.' of "www." was trimmed: nothing is left after the prefix

                const auto text = s.substr (pos, end - pos);
                const auto domain = text.substr (prefixLength);
                const auto domainEnd = std::min (domain.find (U'/'), domain.size());

                if (domainEnd == 0 || (schemeLength == 0 && domain.substr (0, domainEnd).find (U'.') == MdText::npos))
                    return false;

                MdInline link { MdInline::Kind::link, mdToString ((schemeLength == 0 ? MdText (U"http://") : MdText()) + text), {},
                                { mdText (text) } };
                push (std::move (link));
                pos = end;
                return true;
            }

            /** CommonMark appendix A, over the delimiters after `bottom`. Removes them all. */
            void processEmphasis (int bottom)
            {
                std::map<std::pair<char32_t, int>, int> openersBottom;   // (char, closer's original length % 3 + can-open bit)
                auto closer = delimiters.begin();

                while (closer != delimiters.end() && closer->id <= bottom)
                    ++closer;

                while (closer != delimiters.end())
                {
                    if (! closer->canClose)
                    {
                        ++closer;
                        continue;
                    }

                    const auto key = std::make_pair (closer->ch, closer->original % 3 + (closer->canOpen ? 3 : 0));
                    const auto floor = openersBottom.count (key) != 0 ? std::max (bottom, openersBottom[key]) : bottom;
                    auto opener = delimiters.end();

                    for (auto o = closer; o != delimiters.begin();)
                    {
                        --o;

                        if (o->id <= floor)
                            break;

                        if (o->ch != closer->ch || ! o->canOpen)
                            continue;

                        if (o->ch == U'~')
                        {
                            if (o->count != closer->count)
                                continue;
                        }
                        else if ((o->canClose || closer->canOpen) && (o->original + closer->original) % 3 == 0
                                 && ! (o->original % 3 == 0 && closer->original % 3 == 0))
                        {
                            continue;
                        }

                        opener = o;
                        break;
                    }

                    if (opener == delimiters.end())
                    {
                        openersBottom[key] = closer == delimiters.begin() ? bottom : std::prev (closer)->id;

                        if (! closer->canOpen)
                            closer = delimiters.erase (closer);
                        else
                            ++closer;

                        continue;
                    }

                    const int used = closer->ch == U'~' ? 2 : (opener->count >= 2 && closer->count >= 2 ? 2 : 1);
                    MdInline wrapper;
                    wrapper.kind = closer->ch == U'~' ? MdInline::Kind::strike
                                 : used == 2          ? MdInline::Kind::strong
                                                      : MdInline::Kind::emphasis;

                    std::list<MdInline> inner;
                    inner.splice (inner.end(), nodes, std::next (opener->node), closer->node);
                    wrapper.children = finish (inner);
                    nodes.insert (std::next (opener->node), std::move (wrapper));

                    opener->count -= used;
                    closer->count -= used;
                    opener->node->text = opener->node->text.dropLastCharacters (used);
                    closer->node->text = closer->node->text.substring (used);

                    delimiters.erase (std::next (opener), closer);

                    if (opener->count == 0)
                    {
                        nodes.erase (opener->node);
                        delimiters.erase (opener);
                    }

                    if (closer->count == 0)
                    {
                        nodes.erase (closer->node);
                        closer = delimiters.erase (closer);
                    }
                }

                while (! delimiters.empty() && delimiters.back().id > bottom)
                    delimiters.pop_back();
            }

            /** Adjacent text merged, empty text dropped. */
            static std::vector<MdInline> finish (std::list<MdInline>& list)
            {
                std::vector<MdInline> out;

                for (auto& n : list)
                {
                    if (n.kind == MdInline::Kind::text)
                    {
                        if (n.text.isEmpty())
                            continue;

                        if (! out.empty() && out.back().kind == MdInline::Kind::text)
                        {
                            out.back().text += n.text;
                            continue;
                        }
                    }

                    out.push_back (std::move (n));
                }

                return out;
            }

            const MdText& s;
            const MarkdownProfile profile;
            const MdReferences& refs;
            size_t pos = 0;
            MdText pending;
            std::list<MdInline> nodes;
            std::list<MdDelimiter> delimiters;
            std::vector<MdBracket> brackets;
            int lastId = 0;
        };

        //==============================================================================================================
        // Blocks. Paragraph, heading and table-cell text is kept raw in `literal` (cells as text inlines) until every
        // reference definition is known, then parsed as inlines.

        class MdBlockParser
        {
        public:
            MdBlockParser (MarkdownProfile p, MdReferences& r) : profile (p), refs (r) {}

            std::vector<MdBlock> parse (const std::vector<MdText>& lines, bool* blankBetween = nullptr)
            {
                std::vector<MdBlock> out;
                size_t i = 0;
                bool sawBlank = false;

                while (i < lines.size())
                {
                    const auto& line = lines[i];

                    if (mdBlank (line))
                    {
                        sawBlank = ! out.empty();
                        ++i;
                        continue;
                    }

                    if (sawBlank && blankBetween != nullptr)
                        *blankBetween = true;

                    block (lines, i, out);
                    const auto kind = out.empty() ? MdBlock::Kind::paragraph : out.back().kind;
                    // A list that ended on blank lines consumed them.
                    sawBlank = (kind == MdBlock::Kind::bulletList || kind == MdBlock::Kind::orderedList) && listEndedBlank;
                }

                return out;
            }

        private:
            bool gfm() const   { return profile != MarkdownProfile::commonMark; }
            bool math() const  { return profile == MarkdownProfile::fullText; }

            bool interruptsParagraph (const MdText& line) const
            {
                if (mdIndent (line) > 3)
                    return false;

                MdFence f;
                MdMarker m;
                int level = 0, length = 0;
                MdText content;

                if (mdAtxHeading (line, level, content) || mdFenceOpen (line, f) || mdQuoteStart (line) || mdThematicBreak (line))
                    return true;

                if (math() && mdMathOpen (line, length))
                    return true;

                return mdListMarker (line, m) && ! m.empty && (! m.ordered || m.number == 1);
            }

            bool tableStartsAt (const std::vector<MdText>& lines, size_t i) const
            {
                std::vector<MdBlock::Align> aligns;

                return gfm() && i + 1 < lines.size() && lines[i].find (U'|') != MdText::npos && mdIndent (lines[i]) <= 3
                       && mdDelimiterRow (lines[i + 1], aligns) && mdSplitRow (lines[i]).size() == aligns.size();
            }

            void block (const std::vector<MdText>& lines, size_t& i, std::vector<MdBlock>& out)
            {
                const auto& line = lines[i];
                MdFence fence;
                MdMarker marker;
                int level = 0, mathLength = 0;
                MdText content;

                if (mdIndent (line) >= 4)                         indentedCode (lines, i, out);
                else if (mdFenceOpen (line, fence))               fencedCode (lines, i, fence, out);
                else if (math() && mdMathOpen (line, mathLength)) mathBlock (lines, i, mathLength, out);
                else if (mdAtxHeading (line, level, content))     { heading (level, content, out); ++i; }
                else if (mdThematicBreak (line))                  { out.push_back (mdBlock (MdBlock::Kind::rule)); ++i; }
                else if (mdQuoteStart (line))                     quote (lines, i, out);
                else if (mdListMarker (line, marker))             list (lines, i, marker, out);
                else if (tableStartsAt (lines, i))                table (lines, i, out);
                else                                              paragraph (lines, i, out);
            }

            static void heading (int level, const MdText& content, std::vector<MdBlock>& out)
            {
                auto h = mdBlock (MdBlock::Kind::heading);
                h.level = level;
                h.literal = mdToString (content);
                out.push_back (std::move (h));
            }

            static MdText join (const std::vector<MdText>& lines, size_t from, size_t to)
            {
                MdText out;

                for (auto k = from; k < to; ++k)
                {
                    if (k > from)
                        out.push_back (U'\n');

                    out += lines[k];
                }

                return out;
            }

            void indentedCode (const std::vector<MdText>& lines, size_t& i, std::vector<MdBlock>& out)
            {
                std::vector<MdText> body;

                while (i < lines.size() && (mdBlank (lines[i]) || mdIndent (lines[i]) >= 4))
                    body.push_back (mdStripIndent (lines[i++], 4));

                while (! body.empty() && mdBlank (body.back()))
                {
                    body.pop_back();
                    --i;   // the trailing blank lines are not code; leave them to the caller
                }

                auto code = mdBlock (MdBlock::Kind::code);
                code.literal = mdToString (join (body, 0, body.size()));
                out.push_back (std::move (code));
            }

            static void fencedCode (const std::vector<MdText>& lines, size_t& i, const MdFence& fence, std::vector<MdBlock>& out)
            {
                std::vector<MdText> body;
                ++i;

                while (i < lines.size() && ! mdFenceClose (lines[i], fence))
                    body.push_back (mdStripIndent (lines[i++], fence.indent));

                if (i < lines.size())
                    ++i;   // the closing fence

                auto code = mdBlock (MdBlock::Kind::code);
                code.info = mdToString (mdUnescape (fence.info));
                code.literal = mdToString (join (body, 0, body.size()));
                out.push_back (std::move (code));
            }

            static void mathBlock (const std::vector<MdText>& lines, size_t& i, int length, std::vector<MdBlock>& out)
            {
                std::vector<MdText> body;
                const auto indent = mdIndent (lines[i]);
                ++i;

                while (i < lines.size() && ! mdMathClose (lines[i], length))
                    body.push_back (mdStripIndent (lines[i++], indent));

                if (i < lines.size())
                    ++i;

                auto m = mdBlock (MdBlock::Kind::math);
                m.literal = mdToString (join (body, 0, body.size()));
                out.push_back (std::move (m));
            }

            void quote (const std::vector<MdText>& lines, size_t& i, std::vector<MdBlock>& out)
            {
                std::vector<MdText> body;

                while (i < lines.size())
                {
                    const auto& l = lines[i];

                    if (mdQuoteStart (l))
                        body.push_back (mdQuoteStrip (l));
                    else if (! mdBlank (l) && ! body.empty() && ! mdBlank (body.back()) && ! interruptsParagraph (l) && ! startsList (l))
                        body.push_back (mdTrimStart (l));   // a lazy continuation line
                    else
                        break;

                    ++i;
                }

                auto q = mdBlock (MdBlock::Kind::quote);
                q.children = parse (body);
                out.push_back (std::move (q));
            }

            static bool startsList (const MdText& line)
            {
                MdMarker m;
                return mdListMarker (line, m);
            }

            void list (const std::vector<MdText>& lines, size_t& i, const MdMarker& first, std::vector<MdBlock>& out)
            {
                auto list = mdBlock (first.ordered ? MdBlock::Kind::orderedList : MdBlock::Kind::bulletList);
                list.start = first.number;
                bool loose = false, trailingBlank = false;
                MdMarker m;

                while (i < lines.size() && mdListMarker (lines[i], m) && mdSameList (first, m) && ! mdThematicBreak (lines[i]))
                {
                    if (trailingBlank)
                        loose = true;   // a blank line between two items

                    std::vector<MdText> body;
                    const auto& firstLine = lines[i];
                    body.push_back (firstLine.size() > (size_t) m.contentIndent ? firstLine.substr ((size_t) m.contentIndent)
                                                                                : MdText());
                    ++i;

                    while (i < lines.size())
                    {
                        const auto& l = lines[i];

                        if (mdBlank (l))
                        {
                            if (m.empty && body.size() == 1 && mdBlank (body[0]))
                                break;   // an item starts with at most one blank line

                            body.emplace_back();
                            ++i;
                            continue;
                        }

                        if (mdIndent (l) >= m.contentIndent)
                        {
                            body.push_back (l.substr ((size_t) m.contentIndent));
                            ++i;
                            continue;
                        }

                        if (! mdBlank (body.back()) && ! interruptsParagraph (l) && ! startsList (l) && ! endsLazy (body))
                        {
                            body.push_back (mdTrimStart (l));   // a lazy continuation line
                            ++i;
                            continue;
                        }

                        break;
                    }

                    trailingBlank = false;

                    while (body.size() > 1 && mdBlank (body.back()))
                    {
                        body.pop_back();
                        trailingBlank = true;
                    }

                    auto item = mdBlock (MdBlock::Kind::item);
                    bool inner = false;
                    item.children = parse (body, &inner);
                    loose = loose || inner;
                    taskItem (item);
                    list.children.push_back (std::move (item));
                }

                list.tight = ! loose;
                out.push_back (std::move (list));
                listEndedBlank = trailingBlank;
            }

            /** A lazy line continues a paragraph only, never an open fence or code. */
            static bool endsLazy (const std::vector<MdText>& body)
            {
                MdFence f;
                bool inFence = false;

                for (const auto& l : body)
                {
                    if (! inFence && mdFenceOpen (l, f))
                        inFence = true;
                    else if (inFence && mdFenceClose (l, f))
                        inFence = false;
                }

                return inFence || mdIndent (body.back()) >= 4;
            }

            void taskItem (MdBlock& item) const
            {
                if (! gfm() || item.children.empty() || item.children[0].kind != MdBlock::Kind::paragraph)
                    return;

                auto& text = item.children[0].literal;

                if (text.length() < 3 || text[0] != '[' || text[2] != ']' || (text.length() > 3 && text[3] != ' ' && text[3] != '\n'))
                    return;

                const auto mark = text[1];

                if (mark != ' ' && mark != 'x' && mark != 'X')
                    return;

                item.task = mark == ' ' ? 0 : 1;
                text = text.substring (3).trimStart();

                if (text.isEmpty())
                    item.children.erase (item.children.begin());
            }

            void table (const std::vector<MdText>& lines, size_t& i, std::vector<MdBlock>& out)
            {
                auto t = mdBlock (MdBlock::Kind::table);
                mdDelimiterRow (lines[i + 1], t.aligns);
                const auto columns = t.aligns.size();
                auto addRow = [&] (const MdText& line)
                {
                    auto cells = mdSplitRow (line);
                    cells.resize (columns);
                    std::vector<std::vector<MdInline>> row;

                    for (const auto& c : cells)
                        row.push_back ({ MdInline { MdInline::Kind::text, mdToString (c), {}, {} } });

                    t.rows.push_back (std::move (row));
                };

                addRow (lines[i]);
                i += 2;

                while (i < lines.size() && ! mdBlank (lines[i]) && ! interruptsParagraph (lines[i]))
                    addRow (lines[i++]);

                out.push_back (std::move (t));
            }

            void paragraph (const std::vector<MdText>& lines, size_t& i, std::vector<MdBlock>& out)
            {
                std::vector<MdText> body { mdTrimStart (lines[i++]) };
                int level = 0;
                bool setext = false;

                while (i < lines.size())
                {
                    const auto& l = lines[i];

                    if (mdBlank (l))
                        break;

                    if (mdSetextUnderline (l, level))
                    {
                        setext = true;
                        ++i;
                        break;
                    }

                    if (interruptsParagraph (l) || tableStartsAt (lines, i))
                        break;

                    body.push_back (mdTrimStart (l));
                    ++i;
                }

                // MdReference definitions at the start of the paragraph define links and show nothing.
                size_t first = 0;
                MdText label;
                MdReference ref;

                while (first < body.size() && mdReferenceDefinition (body[first], label, ref))
                {
                    refs.emplace (label, ref);
                    ++first;
                }

                if (first == body.size())
                    return;

                auto text = join (body, first, body.size());

                while (! text.empty() && mdIsSpace (text.back()))
                    text.pop_back();

                if (setext)
                {
                    heading (level, text, out);
                    return;
                }

                auto p = mdBlock (MdBlock::Kind::paragraph);
                p.literal = mdToString (text);
                out.push_back (std::move (p));
            }

            const MarkdownProfile profile;
            MdReferences& refs;
            bool listEndedBlank = false;
        };

        void mdParseInlines (std::vector<MdBlock>& blocks, MarkdownProfile profile, const MdReferences& refs)
        {
            for (auto& b : blocks)
            {
                if (b.kind == MdBlock::Kind::paragraph || b.kind == MdBlock::Kind::heading)
                {
                    const auto text = mdToText (b.literal);
                    b.inlines = MdInlineParser (text, profile, refs).parse();
                    b.literal.clear();
                }
                else if (b.kind == MdBlock::Kind::table)
                {
                    for (auto& row : b.rows)
                        for (auto& cell : row)
                        {
                            const auto text = mdToText (cell.empty() ? juce::String() : cell[0].text);
                            cell = MdInlineParser (text, profile, refs).parse();
                        }
                }

                mdParseInlines (b.children, profile, refs);
            }
        }

        //==============================================================================================================
        // inlineText: everything in one paragraph.

        void mdFlatten (const std::vector<MdBlock>& blocks, std::vector<MdInline>& out)
        {
            auto separate = [&]
            {
                if (! out.empty())
                    out.push_back ({ MdInline::Kind::text, " ", {}, {} });
            };

            for (const auto& b : blocks)
            {
                switch (b.kind)
                {
                    case MdBlock::Kind::paragraph:
                    case MdBlock::Kind::heading:
                        separate();
                        out.insert (out.end(), b.inlines.begin(), b.inlines.end());
                        break;

                    case MdBlock::Kind::code:
                    case MdBlock::Kind::math:
                        separate();
                        out.push_back ({ MdInline::Kind::code, b.literal.replaceCharacter ('\n', ' '), {}, {} });
                        break;

                    case MdBlock::Kind::table:
                        for (const auto& row : b.rows)
                            for (const auto& cell : row)
                                if (! cell.empty())
                                {
                                    separate();
                                    out.insert (out.end(), cell.begin(), cell.end());
                                }
                        break;

                    case MdBlock::Kind::rule:
                        break;

                    case MdBlock::Kind::quote:
                    case MdBlock::Kind::bulletList:
                    case MdBlock::Kind::orderedList:
                    case MdBlock::Kind::item:
                        mdFlatten (b.children, out);
                        break;
                }
            }
        }

        void mdMergeText (std::vector<MdInline>& inlines)
        {
            std::vector<MdInline> merged;

            for (auto& n : inlines)
            {
                if (n.kind == MdInline::Kind::text && ! merged.empty() && merged.back().kind == MdInline::Kind::text)
                    merged.back().text += n.text;
                else
                    merged.push_back (std::move (n));
            }

            inlines = std::move (merged);
        }

        //==============================================================================================================
        void mdPlainInlines (const std::vector<MdInline>& inlines, juce::String& out)
        {
            for (const auto& n : inlines)
            {
                switch (n.kind)
                {
                    case MdInline::Kind::text:
                    case MdInline::Kind::code:
                    case MdInline::Kind::math:       out += n.text; break;
                    case MdInline::Kind::softBreak:  out += " "; break;
                    case MdInline::Kind::hardBreak:  out += "\n"; break;
                    case MdInline::Kind::emphasis:
                    case MdInline::Kind::strong:
                    case MdInline::Kind::strike:
                    case MdInline::Kind::link:
                    case MdInline::Kind::image:      mdPlainInlines (n.children, out); break;
                }
            }
        }

        void mdPlainBlocks (const std::vector<MdBlock>& blocks, juce::StringArray& out)
        {
            for (const auto& b : blocks)
            {
                if (b.kind == MdBlock::Kind::paragraph || b.kind == MdBlock::Kind::heading)
                {
                    juce::String text;
                    mdPlainInlines (b.inlines, text);
                    out.add (text);
                }
                else if (b.kind == MdBlock::Kind::code || b.kind == MdBlock::Kind::math)
                {
                    out.add (b.literal);
                }
                else if (b.kind == MdBlock::Kind::table)
                {
                    for (const auto& row : b.rows)
                    {
                        juce::StringArray cells;

                        for (const auto& cell : row)
                        {
                            juce::String text;
                            mdPlainInlines (cell, text);
                            cells.add (text);
                        }

                        out.add (cells.joinIntoString ("\t"));
                    }
                }
                else
                {
                    mdPlainBlocks (b.children, out);
                }
            }
        }

        const char* mdInlineName (MdInline::Kind k)
        {
            switch (k)
            {
                case MdInline::Kind::text:       return "text";
                case MdInline::Kind::emphasis:   return "emphasis";
                case MdInline::Kind::strong:     return "strong";
                case MdInline::Kind::strike:     return "strike";
                case MdInline::Kind::code:       return "code";
                case MdInline::Kind::math:       return "math";
                case MdInline::Kind::link:       return "link";
                case MdInline::Kind::image:      return "image";
                case MdInline::Kind::softBreak:  return "softBreak";
                case MdInline::Kind::hardBreak:  return "hardBreak";
            }

            return "?";
        }

        const char* mdBlockName (MdBlock::Kind k)
        {
            switch (k)
            {
                case MdBlock::Kind::paragraph:    return "paragraph";
                case MdBlock::Kind::heading:      return "heading";
                case MdBlock::Kind::quote:        return "quote";
                case MdBlock::Kind::bulletList:   return "bulletList";
                case MdBlock::Kind::orderedList:  return "orderedList";
                case MdBlock::Kind::item:         return "item";
                case MdBlock::Kind::code:         return "code";
                case MdBlock::Kind::math:         return "math";
                case MdBlock::Kind::rule:         return "rule";
                case MdBlock::Kind::table:        return "table";
            }

            return "?";
        }

        void mdTreeInlines (const std::vector<MdInline>& inlines, int depth, juce::StringArray& out)
        {
            for (const auto& n : inlines)
            {
                auto line = juce::String::repeatedString ("  ", depth) + mdInlineName (n.kind);

                if (n.text.isNotEmpty())
                    line << " \"" << n.text.replace ("\n", "\\n") << "\"";

                if (n.title.isNotEmpty())
                    line << " title=\"" << n.title << "\"";

                out.add (line);
                mdTreeInlines (n.children, depth + 1, out);
            }
        }

        void mdTreeBlocks (const std::vector<MdBlock>& blocks, int depth, juce::StringArray& out)
        {
            for (const auto& b : blocks)
            {
                auto line = juce::String::repeatedString ("  ", depth) + mdBlockName (b.kind);

                if (b.kind == MdBlock::Kind::heading)      line << " " << b.level;
                if (b.kind == MdBlock::Kind::orderedList)  line << " start=" << b.start;
                if ((b.kind == MdBlock::Kind::orderedList || b.kind == MdBlock::Kind::bulletList) && ! b.tight)
                    line << " loose";
                if (b.task >= 0)                           line << (b.task == 1 ? " [x]" : " [ ]");
                if (b.info.isNotEmpty())                   line << " info=\"" << b.info << "\"";
                if (b.literal.isNotEmpty())                line << " \"" << b.literal.replace ("\n", "\\n") << "\"";

                out.add (line);
                mdTreeInlines (b.inlines, depth + 1, out);

                for (const auto& row : b.rows)
                {
                    out.add (juce::String::repeatedString ("  ", depth + 1) + "row");

                    for (const auto& cell : row)
                    {
                        out.add (juce::String::repeatedString ("  ", depth + 2) + "cell");
                        mdTreeInlines (cell, depth + 3, out);
                    }
                }

                mdTreeBlocks (b.children, depth + 1, out);
            }
        }
    }

    MarkdownDocument parseMarkdown (const juce::String& source, MarkdownProfile profile)
    {
        MdReferences refs;
        MdBlockParser blocks (profile, refs);
        MarkdownDocument doc;
        doc.blocks = blocks.parse (mdLines (mdToText (source)));
        mdParseInlines (doc.blocks, profile, refs);

        if (profile == MarkdownProfile::inlineText)
        {
            auto p = mdBlock (MdBlock::Kind::paragraph);
            mdFlatten (doc.blocks, p.inlines);
            mdMergeText (p.inlines);
            doc.blocks.clear();

            if (! p.inlines.empty())
                doc.blocks.push_back (std::move (p));
        }

        return doc;
    }

    juce::String markdownPlainText (const MarkdownDocument& doc)
    {
        juce::StringArray lines;
        mdPlainBlocks (doc.blocks, lines);
        return lines.joinIntoString ("\n");
    }

    juce::String markdownTreeText (const MarkdownDocument& doc)
    {
        juce::StringArray lines;
        mdTreeBlocks (doc.blocks, 0, lines);
        return lines.joinIntoString ("\n");
    }
}
