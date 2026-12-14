#include "MdParse.h"

namespace openui::render::markdown
{
    namespace
    {

        // -------------------------------------------------------------------------------------------------- blocks

        struct Marker
        {
            bool ordered = false;
            int start = 0;
            int contentColumn = 0;
            bool hasContent = false;
        };

        bool parseMarker (V l, Marker& m)
        {
            const int indent = leadingSpaces (l);

            if (indent > 3 || (size_t) indent >= l.size())
                return false;

            size_t k = (size_t) indent;
            const auto c = l[k];

            if (c == U'-' || c == U'+' || c == U'*')
            {
                m.ordered = false;
                ++k;
            }
            else if (isDigit (c))
            {
                size_t digits = 0;
                int value = 0;

                while (k < l.size() && isDigit (l[k]) && digits < 9)
                {
                    value = value * 10 + (int) (l[k] - U'0');
                    ++k;
                    ++digits;
                }

                if (k >= l.size() || (l[k] != U'.' && l[k] != U')'))
                    return false;

                m.ordered = true;
                m.start = value;
                ++k;
            }
            else
                return false;

            if (k >= l.size() || (l[k] != U' ' && l[k] != U'\t'))
                return false;

            size_t spaces = 0;

            while (k + spaces < l.size() && l[k + spaces] == U' ')
                ++spaces;

            m.hasContent = ! isBlank (l.substr (k));
            m.contentColumn = (int) k + (spaces >= 1 && spaces <= 4 && m.hasContent ? (int) spaces : 1);
            return true;
        }

        bool isRule (V l)
        {
            if (leadingSpaces (l) > 3)
                return false;

            const auto t = trimmed (l);

            if (t.size() < 3 || (t[0] != U'-' && t[0] != U'*' && t[0] != U'_'))
                return false;

            return std::all_of (t.begin(), t.end(), [&] (char32_t c) { return c == t[0] || c == U' ' || c == U'\t'; })
                   && std::count (t.begin(), t.end(), t[0]) >= 3;
        }

        bool isAtx (V l, int& level, V& content)
        {
            if (leadingSpaces (l) > 3)
                return false;

            auto t = trimLeft (l);
            size_t k = 0;

            while (k < t.size() && t[k] == U'#')
                ++k;

            if (k < 1 || k > 6 || (k < t.size() && t[k] != U' ' && t[k] != U'\t'))
                return false;

            content = trimmed (t.substr (k));

            // Drop an optional closing run of `#` ("# Title ##").
            size_t hashes = 0;

            while (hashes < content.size() && content[content.size() - 1 - hashes] == U'#')
                ++hashes;

            if (hashes > 0 && (hashes == content.size() || isSpace (content[content.size() - 1 - hashes])))
                content = trimmed (content.substr (0, content.size() - hashes));

            level = (int) k;
            return ! content.empty();
        }

        struct Fence
        {
            char32_t ch = 0;
            int length = 0;
            int indent = 0;
            V info;
        };

        bool parseFence (V l, Fence& f)
        {
            f.indent = leadingSpaces (l);

            if (f.indent > 3 || (size_t) f.indent >= l.size())
                return false;

            const auto ch = l[(size_t) f.indent];

            if (ch != U'`' && ch != U'~')
                return false;

            size_t k = (size_t) f.indent;

            while (k < l.size() && l[k] == ch)
                ++k;

            f.length = (int) k - f.indent;
            f.ch = ch;
            f.info = trimmed (l.substr (k));
            return f.length >= 3 && (ch != U'`' || f.info.find (U'`') == V::npos);
        }

        bool isQuote (V l)
        {
            const int indent = leadingSpaces (l);
            return indent <= 3 && (size_t) indent < l.size() && l[(size_t) indent] == U'>';
        }

        /** A line that starts a new block and so ends a paragraph or a lazy continuation. */
        bool interrupts (V l)
        {
            Fence f;
            Marker m;
            int level = 0;
            V content;

            return parseFence (l, f) || isAtx (l, level, content) || isRule (l) || isQuote (l)
                   || (parseMarker (l, m) && m.hasContent && (! m.ordered || m.start == 1));
        }

        /** Underline of a setext heading: returns 1 for `=`, 2 for `-`, 0 if the line is neither. */
        int setextLevel (V l)
        {
            if (leadingSpaces (l) > 3)
                return 0;

            const auto t = trimmed (l);

            if (t.empty() || (t[0] != U'=' && t[0] != U'-'))
                return 0;

            return std::all_of (t.begin(), t.end(), [&] (char32_t c) { return c == t[0]; }) ? (t[0] == U'=' ? 1 : 2) : 0;
        }

        // Tables -----------------------------------------------------------------------------------------------

        Lines splitCells (V line)
        {
            auto t = trimmed (line);

            if (! t.empty() && t.front() == U'|')
                t.remove_prefix (1);

            if (! t.empty() && t.back() == U'|' && (t.size() < 2 || t[t.size() - 2] != U'\\'))
                t.remove_suffix (1);

            Lines cells;
            U cell;

            for (size_t k = 0; k < t.size(); ++k)
            {
                if (t[k] == U'\\' && k + 1 < t.size() && t[k + 1] == U'|')
                {
                    cell.push_back (U'|');
                    ++k;
                }
                else if (t[k] == U'|')
                {
                    cells.push_back (U (trimmed (cell)));
                    cell.clear();
                }
                else
                    cell.push_back (t[k]);
            }

            cells.push_back (U (trimmed (cell)));
            return cells;
        }

        /** True when `line` is a table delimiter row with exactly `columns` cells (`| --- | :-: |`). */
        bool isDelimiterRow (V line, size_t columns)
        {
            if (line.find (U'|') == V::npos)
                return false;

            const auto cells = splitCells (line);

            if (cells.size() != columns)
                return false;

            for (auto& c : cells)
            {
                V v (c);

                if (! v.empty() && v.front() == U':')
                    v.remove_prefix (1);

                if (! v.empty() && v.back() == U':')
                    v.remove_suffix (1);

                if (v.empty() || ! std::all_of (v.begin(), v.end(), [] (char32_t ch) { return ch == U'-'; }))
                    return false;
            }

            return true;
        }

        // Block parser -----------------------------------------------------------------------------------------

        void parseBlocks (const Ctx& ctx, const Lines& lines, std::vector<MdBlock>& out, int depth);

        MdBlock plainParagraph (const Lines& lines, size_t from, size_t to)
        {
            U raw;

            for (size_t k = from; k < to; ++k)
            {
                if (k > from)
                    raw.push_back (U'\n');

                raw.append (lines[k]);
            }

            MdBlock p;
            p.kind = MdBlock::paragraph;
            MdInline t;
            t.kind = MdInline::Kind::text;
            t.text = fromU (trimmed (raw));

            if (t.text.isNotEmpty())
                p.inlines.push_back (std::move (t));

            return p;
        }

        size_t parseList (const Ctx& ctx, const Lines& lines, size_t i, MdBlock& list, int depth)
        {
            Marker first;
            parseMarker (lines[i], first);
            list.kind = MdBlock::list;
            list.ordered = first.ordered;
            list.level = first.ordered ? first.start : 0;

            while (i < lines.size())
            {
                Marker m;

                if (! parseMarker (lines[i], m) || m.ordered != first.ordered)
                    break;

                const auto column = (size_t) m.contentColumn;
                Lines item { U (lines[i].size() > column ? lines[i].substr (column) : U()) };
                size_t k = i + 1;

                while (k < lines.size())
                {
                    const auto& l = lines[k];

                    if (isBlank (l))
                    {
                        size_t t = k;

                        while (t < lines.size() && isBlank (lines[t]))
                            ++t;

                        if (t < lines.size() && (size_t) leadingSpaces (lines[t]) >= column)
                        {
                            for (; k < t; ++k)
                                item.emplace_back();

                            continue;
                        }

                        break;
                    }

                    if ((size_t) leadingSpaces (l) >= column)
                    {
                        item.push_back (l.substr (column));
                        ++k;
                    }
                    else if (Marker other; ! isBlank (lines[k - 1]) && ! interrupts (l) && ! parseMarker (l, other))
                    {
                        item.push_back (U (trimLeft (l))); // lazy paragraph continuation
                        ++k;
                    }
                    else
                        break;
                }

                MdBlock node;
                node.kind = MdBlock::paragraph;

                // GFM task list item: `[ ] text`, `[x] text`. It needs the closing bracket, a space and some text, so a
                // half-typed `- [` or `- [ ]` stays plain until it is whole.
                if (ctx.gfm)
                {
                    const auto& head = item[0];

                    if (head.size() > 4 && head[0] == U'[' && (head[1] == U' ' || head[1] == U'x' || head[1] == U'X') && head[2] == U']'
                        && head[3] == U' ' && ! isBlank (V (head).substr (4)))
                    {
                        node.task = true;
                        node.checked = head[1] != U' ';
                        item[0] = head.substr (4);
                    }
                }

                std::vector<MdBlock> inner;
                parseBlocks (ctx, item, inner, depth + 1);

                size_t firstChild = 0;

                if (! inner.empty() && inner[0].kind == MdBlock::paragraph)
                {
                    node.inlines = std::move (inner[0].inlines);
                    firstChild = 1;
                }

                for (size_t c = firstChild; c < inner.size(); ++c)
                    node.children.push_back (std::move (inner[c]));

                list.children.push_back (std::move (node));
                i = k;

                size_t t = i;

                while (t < lines.size() && isBlank (lines[t]))
                    ++t;

                Marker next;

                if (t > i && t < lines.size() && parseMarker (lines[t], next) && next.ordered == first.ordered)
                    i = t;
            }

            return i;
        }

        /** A table starting at `i`, or `i` unchanged when the delimiter row is not whole yet. */
        size_t parseTable (const Ctx& ctx, const Lines& lines, size_t i, MdBlock& table)
        {
            if (! ctx.gfm || i + 1 >= lines.size() || lines[i].find (U'|') == U::npos)
                return i;

            const auto header = splitCells (lines[i]);

            if (! isDelimiterRow (lines[i + 1], header.size()))
                return i;

            table.kind = MdBlock::table;
            const auto columns = header.size();

            const auto addRow = [&] (const Lines& cells)
            {
                std::vector<std::vector<MdInline>> row;

                for (size_t c = 0; c < columns; ++c)
                    row.push_back (c < cells.size() ? parseInlines (ctx, cells[c]) : std::vector<MdInline>());

                table.rows.push_back (std::move (row));
            };

            addRow (header);
            size_t k = i + 2;

            while (k < lines.size() && ! isBlank (lines[k]) && ! interrupts (lines[k]))
            {
                addRow (splitCells (lines[k]));
                ++k;
            }

            return k;
        }

        void parseBlocks (const Ctx& ctx, const Lines& lines, std::vector<MdBlock>& out, int depth)
        {
            size_t i = 0;

            while (i < lines.size())
            {
                const U& line = lines[i];

                if (isBlank (line))
                {
                    ++i;
                    continue;
                }

                if (depth > maxBlockDepth)
                {
                    if (auto p = plainParagraph (lines, i, lines.size()); ! p.inlines.empty())
                        out.push_back (std::move (p));

                    return;
                }

                const int indent = leadingSpaces (line);

                if (indent >= 4)
                {
                    MdBlock code;
                    code.kind = MdBlock::codeBlock;
                    size_t k = i;
                    U source;

                    while (k < lines.size() && (isBlank (lines[k]) || leadingSpaces (lines[k]) >= 4))
                    {
                        source.append (lines[k].size() >= 4 ? lines[k].substr (4) : U());
                        source.push_back (U'\n');
                        ++k;
                    }

                    while (! source.empty() && (source.back() == U'\n' || source.back() == U' '))
                        source.pop_back();

                    code.source = fromU (source);
                    out.push_back (std::move (code));
                    i = k;
                    continue;
                }

                Fence fence;

                if (parseFence (line, fence))
                {
                    size_t k = i + 1;
                    bool closed = false;

                    for (; k < lines.size(); ++k)
                    {
                        Fence closing;

                        if (parseFence (lines[k], closing) && closing.ch == fence.ch && closing.length >= fence.length && closing.info.empty())
                        {
                            closed = true;
                            break;
                        }
                    }

                    if (! closed)
                    {
                        // Still being written: the whole open fence, and everything after it, shows as plain text.
                        if (auto p = plainParagraph (lines, i, lines.size()); ! p.inlines.empty())
                            out.push_back (std::move (p));

                        return;
                    }

                    MdBlock code;
                    code.kind = MdBlock::codeBlock;
                    const auto info = fence.info.substr (0, fence.info.find_first_of (U" \t"));
                    code.language = fromU (info);
                    U source;

                    for (size_t c = i + 1; c < k; ++c)
                    {
                        if (c > i + 1)
                            source.push_back (U'\n');

                        source.append (lines[c].substr ((size_t) std::min (leadingSpaces (lines[c]), fence.indent)));
                    }

                    code.source = fromU (source);
                    out.push_back (std::move (code));
                    i = k + 1;
                    continue;
                }

                if (ctx.math && trimmed (line) == U"$$")
                {
                    // Block math: `$$` alone on a line opens it, the next `$$` alone closes it. Open, it is plain text.
                    size_t k = i + 1;

                    while (k < lines.size() && trimmed (lines[k]) != U"$$")
                        ++k;

                    if (k >= lines.size() || k == i + 1)
                    {
                        if (auto p = plainParagraph (lines, i, k >= lines.size() ? lines.size() : k + 1); ! p.inlines.empty())
                            out.push_back (std::move (p));

                        if (k >= lines.size())
                            return;

                        i = k + 1;
                        continue;
                    }

                    U source;

                    for (size_t c = i + 1; c < k; ++c)
                    {
                        if (c > i + 1)
                            source.push_back (U'\n');

                        source.append (lines[c]);
                    }

                    MdBlock p;
                    p.kind = MdBlock::paragraph;
                    MdInline m;
                    m.kind = MdInline::Kind::math;
                    m.text = fromU (trimmed (source));
                    p.inlines.push_back (std::move (m));
                    out.push_back (std::move (p));
                    i = k + 1;
                    continue;
                }

                int level = 0;
                V content;

                if (isAtx (line, level, content))
                {
                    MdBlock h;
                    h.kind = MdBlock::heading;
                    h.level = level;
                    h.inlines = parseInlines (ctx, content);
                    out.push_back (std::move (h));
                    ++i;
                    continue;
                }

                if (isRule (line))
                {
                    MdBlock rule;
                    rule.kind = MdBlock::rule;
                    out.push_back (std::move (rule));
                    ++i;
                    continue;
                }

                if (isQuote (line))
                {
                    Lines inner;
                    size_t k = i;

                    for (; k < lines.size() && isQuote (lines[k]); ++k)
                    {
                        auto rest = lines[k].substr ((size_t) leadingSpaces (lines[k]) + 1);

                        if (! rest.empty() && rest.front() == U' ')
                            rest.erase (0, 1);

                        inner.push_back (std::move (rest));
                    }

                    MdBlock quote;
                    quote.kind = MdBlock::quote;
                    parseBlocks (ctx, inner, quote.children, depth + 1);
                    out.push_back (std::move (quote));
                    i = k;
                    continue;
                }

                Marker marker;

                if (parseMarker (line, marker))
                {
                    MdBlock list;
                    i = parseList (ctx, lines, i, list, depth);
                    out.push_back (std::move (list));
                    continue;
                }

                MdBlock table;

                if (const auto next = parseTable (ctx, lines, i, table); next > i)
                {
                    out.push_back (std::move (table));
                    i = next;
                    continue;
                }

                // Paragraph, or a setext heading when an underline follows.
                Lines text;
                size_t k = i;
                int setext = 0;

                for (; k < lines.size(); ++k)
                {
                    if (isBlank (lines[k]))
                        break;

                    if (k > i)
                    {
                        if ((setext = setextLevel (lines[k])) != 0)
                        {
                            ++k;
                            break;
                        }

                        if (interrupts (lines[k]))
                            break;
                    }

                    text.push_back (U (trimLeft (lines[k])));
                }

                U joined;

                for (size_t t = 0; t < text.size(); ++t)
                {
                    if (t > 0)
                        joined.push_back (U'\n');

                    joined.append (text[t]);
                }

                MdBlock p;
                p.kind = setext != 0 ? MdBlock::heading : MdBlock::paragraph;
                p.level = setext;
                p.inlines = parseInlines (ctx, trimmed (joined));

                if (! p.inlines.empty())
                    out.push_back (std::move (p));

                i = k;
            }
        }

        // inlineOnly: headings, lists, quotes and paragraphs lose their element, so their text runs inline -------

        void addRun (std::vector<MdInline>& run, const std::vector<MdInline>& pieces)
        {
            if (pieces.empty())
                return;

            const auto append = [&] (const MdInline& in)
            {
                if (in.kind == MdInline::Kind::text && ! run.empty() && run.back().kind == MdInline::Kind::text)
                    run.back().text += in.text;
                else
                    run.push_back (in);
            };

            if (! run.empty())
            {
                MdInline space;
                space.text = " ";
                append (space);
            }

            for (auto& in : pieces)
                append (in);
        }

        void flushRun (std::vector<MdInline>& run, std::vector<MdBlock>& out)
        {
            if (run.empty())
                return;

            MdBlock p;
            p.kind = MdBlock::paragraph;
            p.inlines = std::move (run);
            run.clear();
            out.push_back (std::move (p));
        }

        std::vector<MdBlock> flatten (const std::vector<MdBlock>& blocks);

        void flattenInto (const std::vector<MdBlock>& blocks, std::vector<MdInline>& run, std::vector<MdBlock>& out)
        {
            for (auto& b : blocks)
            {
                switch (b.kind)
                {
                    case MdBlock::paragraph:
                    case MdBlock::heading:
                        addRun (run, b.inlines);
                        break;

                    case MdBlock::list:
                        for (auto& item : b.children)
                        {
                            if (item.task)
                            {
                                auto marked = item.inlines;
                                MdInline box;
                                box.text = item.checked ? "[x] " : "[ ] ";
                                marked.insert (marked.begin(), std::move (box));
                                addRun (run, marked);
                            }
                            else
                                addRun (run, item.inlines);

                            flattenInto (item.children, run, out);
                        }
                        break;

                    case MdBlock::quote:
                    {
                        // A quote stays a quote in inlineOnly (research 14.1 strips only p, h1-h6, ul, ol, li).
                        flushRun (run, out);
                        MdBlock q;
                        q.kind = MdBlock::quote;
                        q.children = flatten (b.children);
                        out.push_back (std::move (q));
                        break;
                    }

                    case MdBlock::codeBlock:
                    case MdBlock::rule:
                    case MdBlock::table:
                        flushRun (run, out); // a fence still renders as a block (research 14.1)
                        out.push_back (b);
                        break;
                }
            }
        }

        std::vector<MdBlock> flatten (const std::vector<MdBlock>& blocks)
        {
            std::vector<MdBlock> out;
            std::vector<MdInline> run;
            flattenInto (blocks, run, out);
            flushRun (run, out);
            return out;
        }

        Lines splitLines (const U& text)
        {
            Lines lines;
            U line;
            bool leading = true;

            for (size_t k = 0; k < text.size(); ++k)
            {
                const auto c = text[k];

                if (c == U'\r' || c == U'\n')
                {
                    if (c == U'\r' && k + 1 < text.size() && text[k + 1] == U'\n')
                        ++k;

                    lines.push_back (std::move (line));
                    line.clear();
                    leading = true;
                }
                else if (c == U'\t' && leading)
                    line.append (U"    ");
                else
                {
                    if (c != U' ')
                        leading = false;

                    line.push_back (c);
                }
            }

            lines.push_back (std::move (line));
            return lines;
        }
    }

    std::vector<MdBlock> parseMarkdown (const juce::String& markdown, MdProfile profile) noexcept
    {
        try
        {
            Ctx ctx;
            ctx.gfm = profile != MdProfile::commonMark;
            ctx.hardNewlines = profile == MdProfile::textContent;
            ctx.math = profile == MdProfile::textContent;
            ctx.citations = profile != MdProfile::commonMark;
            ctx.flatten = profile == MdProfile::inlineOnly;

            std::vector<MdBlock> blocks;
            parseBlocks (ctx, splitLines (toU (markdown)), blocks, 0);
            return ctx.flatten ? flatten (blocks) : blocks;
        }
        catch (...)
        {
            try
            {
                MdBlock p;
                MdInline t;
                t.kind = MdInline::Kind::text;
                t.text = markdown;
                p.inlines.push_back (std::move (t));
                return { std::move (p) };
            }
            catch (...)
            {
                return {};
            }
        }
    }
}
