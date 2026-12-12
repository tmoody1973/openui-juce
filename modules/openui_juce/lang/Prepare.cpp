#include "Prepare.h"
#include "Text.h"

#include <algorithm>
#include <optional>
#include <vector>

// Ported from @openuidev/lang-core parser.ts (stripFences, stripComments; MIT, see
// spec/LICENSE.upstream), with one change: comment stripping only lets a quote open a string
// on a code line, so an apostrophe in prose cannot swallow the program (Review Focus 5).
namespace openui::lang
{
    namespace
    {
        using Lines = std::vector<U32>;

        Lines splitLines (const U32& text)
        {
            Lines lines (1);

            for (auto c : text)
            {
                if (c == U'\n')
                    lines.emplace_back();
                else
                    lines.back().push_back (c);
            }

            return lines;
        }

        U32 joinLines (const Lines& lines)
        {
            U32 out;

            for (size_t i = 0; i < lines.size(); ++i)
            {
                if (i > 0)
                    out.push_back (U'\n');

                out += lines[i];
            }

            return out;
        }

        bool startsStatement (const U32& line)  { return lang::startsStatement (line, 0, line.size()); }

        bool startsWith (const U32& s, size_t at, const char32_t* prefix)
        {
            for (size_t i = 0; prefix[i] != 0; ++i)
                if (at + i >= s.size() || s[at + i] != prefix[i])
                    return false;

            return true;
        }

        size_t firstNonBlank (const U32& line)
        {
            size_t i = 0;

            while (i < line.size() && isSpace (line[i]))
                ++i;

            return i;
        }

        U32 trimEnd (U32 s, const char32_t* chars)
        {
            while (! s.empty() && std::char_traits<char32_t>::find (chars, std::char_traits<char32_t>::length (chars), s.back()) != nullptr)
                s.pop_back();

            return s;
        }

        //==============================================================================
        // prompt.md section 7: with marker lines, only `content` section bodies are program text.
        const char32_t* const markerPrefix = U"]]>openui:";

        U32 keepContentSections (const U32& text)
        {
            if (text.find (markerPrefix) == U32::npos)
                return text;

            // A content marker in the middle of a line starts a new line there.
            U32 split;
            const U32 contentMarker = U"]]>openui:content";

            for (size_t i = 0; i < text.size(); ++i)
            {
                if (i > 0 && text[i - 1] != U'\n' && startsWith (text, i, contentMarker.c_str()))
                {
                    const auto after = i + contentMarker.size();

                    if (after >= text.size() || text[after] == U'?' || text[after] == U'\n' || text[after] == U'\r')
                        split.push_back (U'\n');
                }

                split.push_back (text[i]);
            }

            Lines kept;
            bool inContent = true;

            for (auto& line : splitLines (split))
            {
                if (startsWith (line, 0, markerPrefix))
                {
                    auto kind = line.substr (std::char_traits<char32_t>::length (markerPrefix));
                    kind = kind.substr (0, kind.find_first_of (U"?\r"));
                    inContent = kind == U"content";
                    continue;
                }

                if (inContent)
                    kept.push_back (std::move (line));
            }

            return joinLines (kept);
        }

        //==============================================================================
        // Spec 1.2 step 1: fence extraction.
        struct Fence
        {
            U32 tag, rest;
        };

        std::optional<Fence> fenceLine (const U32& line)
        {
            size_t i = 0;

            while (i < line.size() && (line[i] == U' ' || line[i] == U'\t'))
                ++i;

            if (! startsWith (line, i, U"```"))
                return std::nullopt;

            i += 3;

            while (i < line.size() && (line[i] == U' ' || line[i] == U'\t'))
                ++i;

            Fence fence;

            while (i < line.size() && (isIdentChar (line[i]) || line[i] == U'.' || line[i] == U'+' || line[i] == U'-'))
                fence.tag.push_back (line[i++]);

            while (i < line.size() && (line[i] == U' ' || line[i] == U'\t'))
                ++i;

            fence.rest = trimEnd (line.substr (i), U" \t\r");
            return fence;
        }

        /** Code on a fence opener's line (```openui root = ... or ```root = ...), if any. */
        std::optional<U32> openerCode (const Fence& fence)
        {
            if (startsStatement (fence.rest))
                return fence.rest;

            const auto& rest = fence.rest;

            if (! fence.tag.empty() && ! rest.empty() && rest[0] == U'=' && (rest.size() < 2 || rest[1] != U'='))
                return fence.tag + U" " + rest;

            return std::nullopt;
        }

        struct FenceScan
        {
            bool open = false;   // inside a double-quoted string
            int depth = 0;
        };

        void scanCode (const U32& line, FenceScan& state)
        {
            for (size_t i = 0; i < line.size(); ++i)
            {
                const auto c = line[i];

                if (state.open)
                {
                    if (c == U'\\')
                        ++i;
                    else if (c == U'"')
                        state.open = false;
                }
                else if (c == U'"')
                    state.open = true;
                else if (c == U'(' || c == U'[' || c == U'{')
                    ++state.depth;
                else if ((c == U')' || c == U']' || c == U'}') && state.depth > 0)
                    --state.depth;
            }
        }

        /** Whether a block's first code line, after blank and comment lines, starts a statement. */
        bool startsProgram (const U32& block)
        {
            for (const auto& line : splitLines (block))
            {
                const auto i = firstNonBlank (line);

                if (i == line.size() || startsWith (line, i, U"//") || line[i] == U'#')
                    continue;

                return startsStatement (line);
            }

            return false;
        }

        U32 stripFences (const U32& input)
        {
            if (input.find (U"```") == U32::npos)
                return input;

            Lines blocks, outside;
            std::optional<Lines> body;
            bool script = false;
            FenceScan scan;

            for (auto& line : splitLines (input))
            {
                const auto fence = scan.open ? std::nullopt : fenceLine (line);

                if (! fence)
                {
                    if (script)
                        continue;

                    const bool isCode = scan.open || scan.depth > 0 || body.has_value() || startsStatement (line);
                    (body ? *body : outside).push_back (line);

                    if (isCode)
                        scanCode (line, scan);

                    continue;
                }

                scan.depth = 0;   // a fence line ends any statement

                if (body)
                {
                    if (! script)
                        blocks.push_back (joinLines (*body));

                    body.reset();
                    script = false;
                    continue;
                }

                if (fence->rest.find (U"```") != U32::npos)
                    continue;   // a ``` pair on one line is inline code in prose

                const auto code = openerCode (*fence);
                script = juce::String (fromU32 (fence->tag)).equalsIgnoreCase ("openui-js");
                body = code ? Lines { *code } : Lines {};
            }

            if (body && ! script)
                blocks.push_back (joinLines (*body));   // unterminated (streaming)

            for (const auto& b : blocks)
                if (startsProgram (b))
                    return joinLines (blocks);

            bool unfenced = false, allBlank = true;

            for (const auto& l : outside)
                unfenced = unfenced || startsStatement (l);

            for (const auto& b : blocks)
                allBlank = allBlank && firstNonBlank (b) == b.size();

            return unfenced || allBlank ? joinLines (outside) : joinLines (blocks);
        }

        //==============================================================================
        // Spec 1.2 step 2: comment stripping. Strings are tracked on code lines only.
        U32 stripComments (const U32& input)
        {
            auto lines = splitLines (input);
            char32_t quote = 0;
            int depth = 0, openTernaries = 0;
            bool needOperand = false;   // the splitter's rule 3 of 1.4: an empty ternary branch continues

            for (auto& line : lines)
            {
                const auto first = firstNonBlank (line);

                if (quote == 0 && depth == 0 && startsStatement (line))
                {
                    openTernaries = 0;
                    needOperand = false;
                }

                const bool isCode = quote != 0 || depth > 0 || openTernaries > 0 || needOperand || startsStatement (line)
                                 || (first < line.size() && (line[first] == U'?' || line[first] == U':'));

                for (size_t i = 0; i < line.size(); ++i)
                {
                    const auto c = line[i];

                    if (isCode && quote != 0)
                    {
                        if (c == U'\\' && i + 1 < line.size())
                            ++i;
                        else if (c == quote)
                            quote = 0;

                        continue;
                    }

                    if (isCode && (c == U'"' || c == U'\''))
                    {
                        quote = c;
                        needOperand = false;
                        continue;
                    }

                    if (c == U'#' || (c == U'/' && i + 1 < line.size() && line[i + 1] == U'/'))
                    {
                        line = trimEnd (line.substr (0, i), U" \t\r");
                        break;
                    }

                    if (! isCode)
                        continue;

                    if (c == U'(' || c == U'[' || c == U'{')
                    {
                        ++depth;
                        needOperand = false;
                    }
                    else if (c == U')' || c == U']' || c == U'}')
                    {
                        depth = std::max (0, depth - 1);
                    }
                    else if (depth == 0 && c == U'?')
                    {
                        ++openTernaries;
                        needOperand = true;
                    }
                    else if (depth == 0 && c == U':' && openTernaries > 0)
                    {
                        --openTernaries;
                        needOperand = true;
                    }
                    else if (! isSpace (c))
                    {
                        needOperand = false;
                    }
                }
            }

            return joinLines (lines);
        }
    }

    juce::String prepareSource (const juce::String& raw)
    {
        const auto text = keepContentSections (toU32 (raw.trim()));
        return fromU32 (stripComments (stripFences (toU32 (fromU32 (text).trim())))).trim();
    }
}
