#pragma once

// Long text, laid out in windows (Track 2 streaming-cost fix, MOO-950, Ruling M12).
//
// juce::TextLayout::createLayout shapes the whole string every call, and its cost grows faster than the length (about n^1.25 measured:
// 6 ms at 1,500 characters, 35 ms at 6,000, 95 ms at 12,000, Debug build). A streamed paragraph is laid out again after every chunk,
// so one long paragraph made each chunk slower than the last. flowLayout cuts the text into windows of about 800 characters, lays each
// out on its own, keeps every line of a window except the last (that line may end in a word the window cut in half) and starts the
// next window at the start of that last line. Greedy word wrap makes the kept lines the same as a one-shot layout would give. A window
// that is not the last one never changes while text is appended, so its kept lines are cached; only the final window is laid out
// again, which is the same cost for a 20,000 character paragraph as for a 2,000 character one.
//
// JUCE calls used, all read in the fetched sources: AttributedString::getText, getAttribute, getNumAttributes, getWordWrap,
// getLineSpacing, getJustification, getReadingDirection, append (juce_AttributedString.h); TextLayout::createLayout, addLine, getLine,
// getNumLines, getHeight, Line copy, Line::stringRange, lineOrigin, ascent, descent, runs, getLineBounds, Run::stringRange
// (juce_TextLayout.h); Font::toString (juce_Font.h).

#include <map>

namespace openui::render::markdown
{
    namespace flowimpl
    {
        constexpr int windowChars = 800;                // lay out this many characters at a time
        constexpr int minChars = 1200;                  // shorter text is laid out in one piece
        constexpr size_t maxCached = 512;

        struct Window
        {
            std::vector<juce::TextLayout::Line> lines;  // the kept lines, in window coordinates
            float droppedTop = 0.0f;                     // top (baseline - ascent) of the line the next window starts with
            int consumed = 0;                            // characters of the window the kept lines cover
        };

        inline std::map<juce::String, Window>& cache()
        {
            static std::map<juce::String, Window> windows;   // message thread only, like every layout
            return windows;
        }

        inline juce::AttributedString slice (const juce::AttributedString& s, int from, int to)
        {
            juce::AttributedString out;
            out.setWordWrap (s.getWordWrap());
            out.setLineSpacing (s.getLineSpacing());
            out.setJustification (s.getJustification());
            out.setReadingDirection (s.getReadingDirection());

            for (int i = 0; i < s.getNumAttributes(); ++i)
            {
                const auto& a = s.getAttribute (i);

                if (const auto r = a.range.getIntersectionWith ({ from, to }); ! r.isEmpty())
                    out.append (s.getText().substring (r.getStart(), r.getEnd()), a.font, a.colour);
            }

            return out;
        }

        inline juce::String keyOf (const juce::AttributedString& piece, float width)
        {
            juce::String k;
            k << width << '|' << piece.getLineSpacing() << '|' << piece.getText().length() << '|' << piece.getText();

            for (int i = 0; i < piece.getNumAttributes(); ++i)
            {
                const auto& a = piece.getAttribute (i);
                // Full font identity (Track 2 re-review N-4): toString holds only the family, height and style, so two fonts that
                // differ in metrics kind, horizontal scale, kerning or underline would otherwise share a cached layout.
                const auto& f = a.font;
                k << '|' << a.range.getStart() << ',' << a.range.getEnd() << ',' << f.toString() << ',' << (int) f.getMetricsKind() << ','
                  << f.getHorizontalScale() << ',' << f.getExtraKerningFactor() << ',' << (int) f.isUnderlined() << ',' << (int) a.colour.getARGB();
            }

            return k;
        }

        /** Hebrew to Thaana, NKo, Samaritan, Mandaic, Syriac Supplement and Arabic Extended (0590-08FF), the Hebrew and Arabic
            presentation forms (FB1D-FDFF, FE70-FEFF), the right to left supplementary scripts (10800-10FFF, 1E800-1EFFF) and the
            bidi controls RLM, RLE, RLO and RLI. Supplementary emoji and symbols stay left to right. */
        inline bool isRightToLeft (juce::juce_wchar ch)
        {
            return (ch >= 0x0590 && ch <= 0x08FF) || ch == 0x200F || ch == 0x202B || ch == 0x202E || ch == 0x2067
                   || (ch >= 0xFB1D && ch <= 0xFDFF) || (ch >= 0xFE70 && ch <= 0xFEFF)
                   || (ch >= 0x10800 && ch <= 0x10FFF) || (ch >= 0x1E800 && ch <= 0x1EFFF);
        }

        inline bool hasRightToLeft (const juce::String& text)
        {
            for (auto c = text.getCharPointer(); ! c.isEmpty();)
                if (isRightToLeft (c.getAndAdvance()))
                    return true;

            return false;
        }

        // What TextLayout::recalculateSize (private, juce_TextLayout.cpp:525) does: the union of the line bounds is the size, and the
        // lines move left by the union's x.
        inline juce::Rectangle<float> boundsOf (const std::vector<std::unique_ptr<juce::TextLayout::Line>>& lines)
        {
            auto bounds = lines.front()->getLineBounds();

            for (const auto& l : lines)
                bounds = bounds.getUnion (l->getLineBounds());

            return bounds;
        }
    }

    struct FlowSize
    {
        float width = 0.0f, height = 0.0f;
    };

    /** Lays `text` out at `maxWidth` into `out`, as juce::TextLayout::createLayout would, and returns its size. Long, left to right,
        left justified, word wrapped text goes through the window cache; everything else is one createLayout call. A composed layout
        cannot set TextLayout's own width and height (private), so callers read the returned size, not `out.getWidth()`. */
    inline FlowSize flowLayout (juce::TextLayout& out, const juce::AttributedString& text, float maxWidth)
    {
        using namespace flowimpl;
        const int total = text.getText().length();

        const auto whole = [&]
        {
            out.createLayout (text, maxWidth);
            return FlowSize { out.getWidth(), out.getHeight() };
        };

        if (total < minChars || text.getWordWrap() != juce::AttributedString::byWord || text.getJustification() != juce::Justification::left || hasRightToLeft (text.getText()))
            return whole();

        auto& windows = cache();

        if (windows.size() > maxCached)
            windows.clear();

        std::vector<std::unique_ptr<juce::TextLayout::Line>> composed;
        float offset = 0.0f, prevDroppedTop = 0.0f;
        int start = 0;

        while (start < total)
        {
            const int end = std::min (total, start + windowChars);
            const bool last = end == total;
            const auto piece = slice (text, start, end);
            const auto key = (last ? "L|" : "M|") + keyOf (piece, maxWidth);
            const Window* w = nullptr;
            Window fresh;

            if (const auto it = windows.find (key); it != windows.end())
            {
                w = &it->second;
            }
            else
            {
                juce::TextLayout layout;
                layout.createLayout (piece, maxWidth);
                const int n = layout.getNumLines();

                if (n == 0 || (! last && n < 2))
                    return whole();   // one line a window: cannot tell where a line really ends

                const int keep = last ? n : n - 1;

                for (int i = 0; i < keep; ++i)
                    fresh.lines.push_back (layout.getLine (i));

                {
                    const auto& dropped = layout.getLine (n - 1);
                    fresh.droppedTop = last ? 0.0f : dropped.lineOrigin.y - dropped.ascent;
                }
                fresh.consumed = last ? end - start : layout.getLine (n - 1).stringRange.getStart();

                if (fresh.consumed <= 0)
                    return whole();

                w = last ? &fresh : &(windows[key] = std::move (fresh));
            }

            // This window's first line lands where the previous window's dropped line sat. Compared by line top, not baseline: the
            // dropped line was cut at the window edge, so its ascent counts only the fonts before the cut, while the first line here
            // is whole (juce_JustifiedText.cpp:229-326 puts the baseline at line top + the tallest ascent on the line).
            if (start > 0)
                offset += prevDroppedTop - (w->lines.front().lineOrigin.y - w->lines.front().ascent);

            for (const auto& l : w->lines)
            {
                auto copy = std::make_unique<juce::TextLayout::Line> (l);
                copy->stringRange += start;
                copy->lineOrigin.y += offset;

                for (auto* run : copy->runs)
                    run->stringRange += start;

                composed.push_back (std::move (copy));
            }

            prevDroppedTop = w->droppedTop;
            start += w->consumed;
        }

        const auto bounds = boundsOf (composed);
        juce::TextLayout result;

        for (auto& l : composed)
        {
            l->lineOrigin.x -= bounds.getX();
            result.addLine (std::move (l));
        }

        out = std::move (result);
        return FlowSize { bounds.getWidth(), bounds.getHeight() };
    }
}
