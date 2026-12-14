// MdLayout's base style and its read-only queries (Milestone 5, Task 2.4, MOO-950; split out of MdLayout.cpp to keep it under the 800
// line cap). Included from Markdown.cpp right after MdLayout.cpp, so it shares that file's layoutimpl names.

namespace openui::render::markdown
{
    void MdLayout::setBase (float sizePixels, bool heavy, float lineHeight)
    {
        if (juce::exactlyEqual (sizePixels, baseSize) && heavy == baseHeavy && juce::exactlyEqual (lineHeight, baseLine))
            return;

        baseSize = sizePixels;
        baseHeavy = heavy;
        baseLine = lineHeight;
        dropThemeCache();
    }

    layoutimpl::Ctx MdLayout::context() const
    {
        layoutimpl::Ctx c { *tokens, ink, secondaryInk };
        c.size = baseSize;
        c.lineMul = baseLine;
        c.bold = baseHeavy;
        return c;
    }

    int MdLayout::naturalWidth()
    {
        if (natural < 0)
        {
            // Each block laid out far wider than any line, so nothing wraps; the widest text edge is the natural width. The cache
            // is not used: this width is not one the view is placed at, and it would evict the real ones.
            constexpr int probe = 1 << 14;
            float widest = 0.0f;

            for (auto& b : blocks)
                for (auto& item : layoutimpl::build (b, probe, context()).items)
                    if (item.kind == layoutimpl::Item::text)
                        widest = juce::jmax (widest, item.r.getX() + item.layout.getWidth());

            natural = (int) std::ceil (widest);
        }

        return natural;
    }

    std::vector<juce::Font> MdLayout::textFonts() const
    {
        std::vector<juce::Font> out;

        for (auto& p : placed)
            for (auto& item : p.layout->items)
                if (item.kind == layoutimpl::Item::text)
                    for (auto& line : item.layout)
                        for (auto* run : line.runs)
                            out.push_back (run->font);

        return out;
    }

    namespace
    {
        void plainOf (const std::vector<MdInline>& v, juce::String& out)
        {
            for (auto& i : v)
            {
                if (i.kind == MdInline::Kind::text || i.kind == MdInline::Kind::code || i.kind == MdInline::Kind::math
                    || i.kind == MdInline::Kind::citation)
                    out << i.text;

                plainOf (i.children, out);
            }
        }

        void plainOf (const std::vector<MdBlock>& v, juce::String& out)
        {
            for (auto& b : v)
            {
                if (out.isNotEmpty() && ! out.endsWithChar ('\n'))
                    out << '\n';

                if (b.kind == MdBlock::codeBlock)
                    out << b.source.trim();

                plainOf (b.inlines, out);
                plainOf (b.children, out);

                for (auto& row : b.rows)
                {
                    for (auto& cell : row)
                    {
                        plainOf (cell, out);
                        out << ' ';
                    }

                    out << '\n';
                }
            }
        }
    }

    juce::String MdLayout::plainText() const
    {
        juce::String out;
        plainOf (blocks, out);
        return out.trimEnd();
    }
}
