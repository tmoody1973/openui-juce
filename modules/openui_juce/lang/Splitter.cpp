#include "Splitter.h"

#include <algorithm>

namespace openui::lang
{
    std::vector<StatementSpan> splitStatements (const U32& t, bool streamEnded)
    {
        std::vector<StatementSpan> spans;
        const auto n = t.size();
        size_t pos = 0;

        while (pos < n)
        {
            while (pos < n && isSpace (t[pos]))
                ++pos;

            if (pos >= n)
                break;

            const auto start = pos;
            auto lineEnd = t.find (U'\n', start);

            if (lineEnd == U32::npos)
                lineEnd = n;

            // A line that does not start `name =` is skipped whole (spec 1.4). Its quotes and
            // brackets are not tracked, so prose cannot open a string or a bracket.
            if (! startsStatement (t, start, lineEnd))
            {
                spans.push_back ({ (int) start, (int) lineEnd, lineEnd < n || streamEnded });

                if (lineEnd >= n)
                    break;

                pos = lineEnd + 1;
                continue;
            }

            int depth = 0, openTernaries = 0;
            char32_t quote = 0;
            bool escaped = false, needOperand = false, closed = false;
            auto i = start;

            for (; i < n; ++i)
            {
                const auto c = t[i];

                if (quote != 0)
                {
                    if (escaped)          escaped = false;
                    else if (c == '\\')   escaped = true;
                    else if (c == quote)  quote = 0;

                    continue;
                }

                if (c == '"' || c == '\'')                  { quote = c; needOperand = false; continue; }
                if (c == '(' || c == '[' || c == '{')       { ++depth; needOperand = false; continue; }
                if (c == ')' || c == ']' || c == '}')       { depth = std::max (0, depth - 1); continue; }

                if (depth > 0)
                    continue;

                if (c == '?')                               { ++openTernaries; needOperand = true; continue; }
                if (c == ':' && openTernaries > 0)          { --openTernaries; needOperand = true; continue; }

                if (c == '\n')
                {
                    // Rule 3 of 1.4: a ternary whose branch is still empty, or whose `:` has not come.
                    if (needOperand || openTernaries > 0)
                        continue;

                    auto next = i + 1;

                    while (next < n && isSpace (t[next]))
                        ++next;

                    if (next >= n)
                    {
                        closed = streamEnded;   // the next line has not arrived: provisional (spec 4 rule 1)
                        break;
                    }

                    if (t[next] == '?')
                        continue;

                    closed = true;
                    break;
                }

                if (! isSpace (c))
                    needOperand = false;
            }

            spans.push_back ({ (int) start, (int) i, closed || streamEnded });

            if (! closed || i >= n)
                break;

            pos = i + 1;
        }

        return spans;
    }

    std::vector<StatementSpan> splitStatements (const juce::String& prepared, bool streamEnded)
    {
        return splitStatements (toU32 (prepared), streamEnded);
    }
}
