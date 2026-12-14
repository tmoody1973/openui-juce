// Markdown layout (Milestone 5, Task 2.2, MOO-950). Included by Markdown.cpp, which is the family's unity file.
// JUCE calls used, all read in the fetched sources: AttributedString::append (font, colour), setWordWrap, setLineSpacing
// (juce_AttributedString.h); TextLayout::createLayout, draw, getHeight, begin/end, Line::lineOrigin/ascent/descent/runs,
// Run::stringRange/glyphs, Glyph::anchor/width (juce_TextLayout.h); FontOptions::withName/withStyleFlags/withPointHeight
// (juce_FontOptions.h). juce::Font has underline but no strikethrough, so the strike is a 1 px fill drawn by hand.

namespace openui::render::markdown
{
    namespace layoutimpl
    {
        using theme::Tokens;

        constexpr float bodySize = 16.0f, bodyLine = 24.0f;   // 16 px at 1.5 (research 14, item 5)
        constexpr float monoRatio = 14.0f / 16.0f;            // code is 14 px beside 16 px text; it scales with the base size
        constexpr int listIndent = 20, itemGap = 8, codePad = 25, quoteBar = 4, quoteIndent = 20, boxSize = 14;
        constexpr int cellPadX = 8, cellPadY = 6;

        struct Item
        {
            enum Kind { text, fill, box, tick, chip } kind = fill;
            juce::Rectangle<float> r;
            juce::Colour colour, colour2;
            float corner = 0.0f;
            juce::Rectangle<float> clip;   // empty: none
            bool codeFallback = false;     // the built-in code block painting, skipped when the view overlays its own
            juce::TextLayout layout;   // text only
            float textWidth = 0.0f;    // text only: the laid out width (a windowed layout cannot set its own, see MdFlow.h)
        };

        struct BlockLayout
        {
            int height = 0;
            std::vector<Item> items;
            std::vector<MdLink> links;
            std::vector<MdCodeBlock> codeBlocks;
        };

        struct Style
        {
            float size = bodySize;
            bool bold = false, italic = false, mono = false;
            juce::Colour colour;
            float lineBox = bodyLine;
        };

        struct Span
        {
            juce::Range<int> chars;
            bool strike = false, chip = false;
            juce::String href;
        };

        struct Rich
        {
            juce::AttributedString str;
            std::vector<Span> spans;
        };

        struct Ctx
        {
            const Tokens& t;
            juce::Colour ink, secondaryInk;   // from the view, so a host look's text colour is honoured
            bool italic = false;              // inside a block quote
            float size = bodySize;            // the base text (setBase): a retrofitted component sets its own
            float lineMul = 1.5f;
            bool bold = false;
        };

        inline juce::Font fontFor (const Style& s)
        {
            return juce::Font (juce::FontOptions()
                                   .withName (s.mono ? juce::Font::getDefaultMonospacedFontName() : juce::Font::getDefaultSansSerifFontName())
                                   .withStyleFlags ((s.bold ? juce::Font::bold : 0) | (s.italic ? juce::Font::italic : 0))
                                   .withPointHeight (s.size));
        }

        inline void appendText (Rich& r, const juce::String& text, const Style& s)
        {
            if (text.isNotEmpty())
                r.str.append (text, fontFor (s), s.colour);
        }

        inline void addInlines (Rich& r, const std::vector<MdInline>& v, Style s, const Tokens& t)
        {
            for (auto& i : v)
            {
                const int start = r.str.getText().length();

                switch (i.kind)
                {
                    case MdInline::Kind::text:     appendText (r, i.text, s); break;
                    case MdInline::Kind::emphasis: { auto c = s; c.italic = true; addInlines (r, i.children, c, t); break; }
                    case MdInline::Kind::strong:   { auto c = s; c.bold = true; addInlines (r, i.children, c, t); break; }
                    case MdInline::Kind::math:     { auto c = s; c.mono = true; c.size = s.size * monoRatio; appendText (r, i.text, c); break; }
                    case MdInline::Kind::code:
                    {
                        // A chip (research 14: radius 4, padding 2 px 4 px, sunk fill, 1 px border): a thin space each side is the padding.
                        auto c = s;
                        c.mono = true;
                        c.size = s.size * monoRatio;
                        const juce::String pad (juce::CharPointer_UTF8 ("\xe2\x80\x89"));
                        appendText (r, pad + i.text + pad, c);
                        r.spans.push_back ({ { start, r.str.getText().length() }, false, true, {} });
                        break;
                    }
                    case MdInline::Kind::citation: { auto c = s; c.colour = t.link; appendText (r, i.text, c); break; }
                    case MdInline::Kind::link:
                    {
                        auto c = s;
                        c.colour = t.link;
                        addInlines (r, i.children, c, t);

                        if (const int end = r.str.getText().length(); end > start)
                            r.spans.push_back ({ { start, end }, false, false, i.href });

                        break;
                    }
                    case MdInline::Kind::strike:
                    {
                        addInlines (r, i.children, s, t);

                        if (const int end = r.str.getText().length(); end > start)
                            r.spans.push_back ({ { start, end }, true, false, {} });

                        break;
                    }
                }
            }
        }

        /** Lays `r` out at `maxWidth`, adds the text, its link rectangles and its strike lines to `out` at `origin`, and returns
            the height in whole pixels (rounded per text block, so heights add up exactly). `rightEdge` >= 0 right-aligns the text
            to that x (list markers). */
        inline int addText (BlockLayout& out, Rich& r, juce::Point<float> origin, int maxWidth, const Style& base, juce::AttributedString::WordWrap wrap,
                     float lineBox, float rightEdge = -1.0f)
        {
            if (r.str.getText().isEmpty())
                return 0;

            const auto f = fontFor (base);
            r.str.setWordWrap (wrap);
            // JUCE adds the spacing between lines, so a single line is its natural height (about 19 px at 16 px). A CSS line box is
            // the full 24 px, so the first line is moved down by half the difference and the block grows by all of it.
            const float natural = f.getAscent() + f.getDescent();
            const float extra = lineBox > 0.0f ? juce::jmax (0.0f, lineBox - natural) : 0.0f;
            r.str.setLineSpacing (extra);

            Item item;
            item.kind = Item::text;
            const auto size = flowLayout (item.layout, r.str, (float) maxWidth);
            item.textWidth = size.width;

            if (rightEdge >= 0.0f && item.layout.getNumLines() > 0)
                origin.x += rightEdge - item.layout.getLine (0).getLineBoundsX().getEnd();

            std::vector<Item> strikes, chips;
            origin.y += extra * 0.5f;
            const int height = juce::jmax (0, juce::roundToInt (size.height + extra));
            item.r = { origin.x, origin.y, (float) maxWidth, (float) height };

            for (auto& line : item.layout)
                for (auto* run : line.runs)
                    for (auto& sp : r.spans)
                    {
                        const auto ov = sp.chars.getIntersectionWith (run->stringRange);

                        if (ov.isEmpty())
                            continue;

                        const int n = run->stringRange.getLength();
                        float x0, x1;

                        if (n > 0 && run->glyphs.size() == n)
                        {
                            const auto& a = run->glyphs.getReference (ov.getStart() - run->stringRange.getStart());
                            const auto& b = run->glyphs.getReference (ov.getEnd() - 1 - run->stringRange.getStart());
                            x0 = a.anchor.x;
                            x1 = b.anchor.x + b.width;
                        }
                        else
                        {
                            const auto bx = run->getRunBoundsX();
                            x0 = bx.getStart() + bx.getLength() * (float) (ov.getStart() - run->stringRange.getStart()) / (float) juce::jmax (1, n);
                            x1 = bx.getStart() + bx.getLength() * (float) (ov.getEnd() - run->stringRange.getStart()) / (float) juce::jmax (1, n);
                        }

                        x0 += origin.x + line.lineOrigin.x;
                        x1 += origin.x + line.lineOrigin.x;
                        const float baseline = origin.y + line.lineOrigin.y;

                        if (sp.chip)
                        {
                            Item chip;
                            chip.kind = Item::chip;
                            chip.colour = base.colour.withAlpha (0.08f);
                            chip.colour2 = base.colour.withAlpha (0.25f);
                            chip.r = { x0, baseline - line.ascent + 1.0f, x1 - x0, line.ascent + line.descent - 2.0f };
                            chips.push_back (std::move (chip));
                        }
                        else if (sp.strike)
                        {
                            Item s;
                            s.kind = Item::fill;
                            s.colour = base.colour;
                            // Through the middle of the lower-case letters: about a quarter of the ascent above the baseline (half the x-height).
                            s.r = { x0, std::floor (baseline - line.ascent * 0.23f), x1 - x0, 1.0f };
                            strikes.push_back (std::move (s));
                        }
                        else
                        {
                            out.links.push_back ({ { x0, baseline - line.ascent, x1 - x0, line.ascent + line.descent }, sp.href });
                        }
                    }

            for (auto& k : chips)   // behind the text
                out.items.push_back (std::move (k));

            out.items.push_back (std::move (item));   // the text first, so the strike lines are drawn over it

            for (auto& s : strikes)
                out.items.push_back (std::move (s));

            return height;
        }

        using Wrap = juce::AttributedString::WordWrap;

        inline float topMargin (const MdBlock& b)
        {
            switch (b.kind)
            {
                case MdBlock::rule:      return 48.0f;
                case MdBlock::quote:     return 25.0f;
                case MdBlock::codeBlock: return 8.0f;
                case MdBlock::paragraph:
                case MdBlock::heading:
                case MdBlock::list:
                case MdBlock::table:     return 0.0f;
            }

            return 0.0f;
        }

        inline float bottomMargin (const MdBlock& b, const MdBlock* next)
        {
            switch (b.kind)
            {
                case MdBlock::heading:   return next != nullptr && next->kind == MdBlock::paragraph ? 8.0f : 18.0f;
                case MdBlock::paragraph: return next != nullptr && next->kind == MdBlock::paragraph ? mdParagraphGap : 0.0f;
                case MdBlock::list:      return b.ordered ? 20.0f : 24.0f;
                case MdBlock::rule:      return 48.0f;
                case MdBlock::quote:     return 25.0f;
                case MdBlock::codeBlock: return 8.0f;
                case MdBlock::table:     return 20.0f;
            }

            return 0.0f;
        }

        /** The space above block `i` of `v`: adjacent margins collapse to the larger one, the first block has none. */
        inline int gapBefore (const std::vector<MdBlock>& v, size_t i)
        {
            if (i == 0)
                return 0;

            return juce::roundToInt (juce::jmax (bottomMargin (v[i - 1], &v[i]), topMargin (v[i])));
        }

        inline void absorb (BlockLayout& dst, const BlockLayout& src, float dx, float dy)
        {
            for (auto item : src.items)
            {
                item.r.translate (dx, dy);
                item.clip.translate (dx, dy);
                dst.items.push_back (std::move (item));
            }

            for (auto k : src.codeBlocks)
            {
                k.bounds.translate (dx, dy);
                dst.codeBlocks.push_back (std::move (k));
            }

            for (auto l : src.links)
            {
                l.bounds.translate (dx, dy);
                dst.links.push_back (std::move (l));
            }
        }

        BlockLayout build (const MdBlock&, int width, const Ctx&);

        inline BlockLayout sequence (const std::vector<MdBlock>& v, int width, const Ctx& c)
        {
            BlockLayout out;
            int y = 0;

            for (size_t i = 0; i < v.size(); ++i)
            {
                y += gapBefore (v, i);
                auto b = build (v[i], width, c);
                absorb (out, b, 0.0f, (float) y);
                y += b.height;
            }

            out.height = y;
            return out;
        }

        // Line boxes (research 14): body 16 px at 1.5, block quote 1.625; a heading sets 1.25 itself.
        inline Style bodyStyle (const Ctx& c)
        {
            Style s;
            s.size = c.size;
            s.bold = c.bold;
            s.colour = c.ink;
            s.italic = c.italic;
            s.lineBox = c.size * (c.italic ? 1.625f : c.lineMul);   // 24 and 26 at the default 16 px
            return s;
        }

        inline int addInlineText (BlockLayout& out, const std::vector<MdInline>& v, juce::Point<float> at, int width, Style s, const Ctx& c)
        {
            Rich r;
            addInlines (r, v, s, c.t);
            return addText (out, r, at, width, s, Wrap::byWord, s.lineBox);
        }

        inline BlockLayout buildList (const MdBlock& b, int width, const Ctx& c)
        {
            BlockLayout out;
            int y = 0, number = b.level;
            const float lineBox = bodyStyle (c).lineBox;
            const int inner = juce::jmax (1, width - listIndent);

            for (size_t k = 0; k < b.children.size(); ++k)
            {
                auto& item = b.children[k];
                if (k > 0)
                    y += itemGap;

                const int textH = juce::jmax ((int) lineBox, addInlineText (out, item.inlines, { (float) listIndent, (float) y }, inner, bodyStyle (c), c));

                if (item.task)
                {
                    Item box;
                    box.kind = item.checked ? Item::tick : Item::box;
                    box.r = { 0.0f, (float) y + (lineBox - boxSize) * 0.5f, (float) boxSize, (float) boxSize };
                    box.colour = item.checked ? c.t.primary : c.secondaryInk;
                    box.colour2 = c.t.onPrimary;
                    box.corner = c.t.radiusSmall;   // a checkbox is a key
                    out.items.push_back (std::move (box));
                }
                else
                {
                    Rich m;
                    Style ms = bodyStyle (c);
                    ms.colour = c.secondaryInk;
                    ms.italic = false;
                    appendText (m, b.ordered ? juce::String (number) + "." : juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa2")), ms);
                    addText (out, m, { 0.0f, (float) y }, 200, ms, Wrap::none, lineBox, (float) listIndent - 6.0f);
                }

                ++number;
                y += textH;

                if (! item.children.empty())
                {
                    y += itemGap;
                    auto nested = sequence (item.children, inner, c);
                    absorb (out, nested, (float) listIndent, (float) y);
                    y += nested.height;
                }
            }

            out.height = y;
            return out;
        }

        inline BlockLayout buildTable (const MdBlock& b, int width, const Ctx& c)
        {
            BlockLayout out;

            if (b.rows.empty() || b.rows[0].empty())
                return out;

            const int cols = (int) b.rows[0].size();
            const int colW = juce::jmax (1, width / cols);
            int y = 0;

            for (size_t row = 0; row < b.rows.size(); ++row)
            {
                int rowH = 0;
                Style s = bodyStyle (c);
                s.bold = c.bold || row == 0;

                for (int col = 0; col < cols && col < (int) b.rows[row].size(); ++col)
                    rowH = juce::jmax (rowH, addInlineText (out, b.rows[row][(size_t) col],
                                                            { (float) (col * colW + cellPadX), (float) (y + cellPadY) },
                                                            juce::jmax (1, colW - 2 * cellPadX), s, c));

                rowH = juce::jmax ((int) bodyStyle (c).lineBox, rowH) + 2 * cellPadY;
                Item line;
                line.colour = row == 0 ? c.t.border : c.t.hairline;
                line.r = { 0.0f, (float) (y + rowH - 1), (float) width, 1.0f };
                out.items.push_back (std::move (line));
                y += rowH;
            }

            out.height = y;
            return out;
        }

        inline BlockLayout buildHeading (const MdBlock& b, int width, const Ctx& c)
        {
            BlockLayout out;
            auto s = bodyStyle (c);
            s.bold = true;
            s.lineBox = c.size * 1.25f;   // 20 at 16 px
            // JUCE has only regular and bold (700): headings are 600 and strong 560 in the reference. Ruling M5.
            // every level is 16 px at weight 600 (research 14, item 5)
            out.height = addInlineText (out, b.inlines, {}, width, s, c);
            return out;
        }

        inline BlockLayout buildQuote (const MdBlock& b, int width, const Ctx& c)
        {
            BlockLayout out;
            auto inner = c;
            inner.italic = true;
            auto kids = b.children;
            const juce::String open (juce::CharPointer_UTF8 ("\xe2\x80\x9c")), close (juce::CharPointer_UTF8 ("\xe2\x80\x9d"));

            // The reference adds curly quotes with ::before on the first child and ::after on the last (research 14).
            if (! kids.empty() && (kids.front().kind == MdBlock::paragraph || kids.front().kind == MdBlock::heading))
            {
                MdInline q;
                q.text = open;
                kids.front().inlines.insert (kids.front().inlines.begin(), std::move (q));
            }

            if (! kids.empty() && (kids.back().kind == MdBlock::paragraph || kids.back().kind == MdBlock::heading))
            {
                MdInline q;
                q.text = close;
                kids.back().inlines.push_back (std::move (q));
            }

            auto seq = sequence (kids, juce::jmax (1, width - quoteIndent), inner);
            Item bar;
            bar.colour = c.ink.withAlpha (0.7f);
            bar.r = { 0.0f, 0.0f, (float) quoteBar, (float) seq.height };
            out.items.push_back (std::move (bar));
            absorb (out, seq, (float) quoteIndent, 0.0f);
            out.height = seq.height;
            return out;
        }

        inline BlockLayout buildRule (int width, const Ctx& c)
        {
            BlockLayout out;
            Item line;
            line.colour = c.t.border;
            line.r = { 0.0f, 0.0f, (float) width, 1.0f };
            out.items.push_back (std::move (line));
            out.height = 1;
            return out;
        }

        inline BlockLayout buildCodeBlock (const MdBlock& b, int width, const Ctx& c)
        {
            BlockLayout out;
            Rich r;
            Style s;
            s.size = c.size * monoRatio;
            s.mono = true;
            s.colour = c.t.codePlain;
            appendText (r, b.source.trim(), s);
            BlockLayout text;
            const int h = addText (text, r, { (float) codePad, (float) codePad }, juce::jmax (1, width - 2 * codePad), s, Wrap::none, 0.0f);
            out.height = h + 2 * codePad;
            Item bg;
            bg.colour = c.t.display;
            bg.corner = c.t.radiusMedium;
            bg.r = { 0.0f, 0.0f, (float) width, (float) out.height };
            bg.codeFallback = true;

            for (auto& it : text.items)   // a long line is cut at the block, not drawn to the edge of the view
            {
                it.codeFallback = true;
                it.clip = bg.r;
            }

            out.items.push_back (std::move (bg));
            absorb (out, text, 0.0f, 0.0f);
            out.codeBlocks.push_back ({ bg.r, b.language.isEmpty() ? juce::String ("text") : b.language, b.source.trim() });
            return out;
        }

        BlockLayout build (const MdBlock& b, int width, const Ctx& c)
        {
            width = juce::jmax (1, width);

            switch (b.kind)
            {
                case MdBlock::paragraph:
                {
                    BlockLayout out;
                    out.height = addInlineText (out, b.inlines, {}, width, bodyStyle (c), c);
                    return out;
                }

                case MdBlock::heading:   return buildHeading (b, width, c);
                case MdBlock::list:      return buildList (b, width, c);
                case MdBlock::table:     return buildTable (b, width, c);
                case MdBlock::quote:     return buildQuote (b, width, c);
                case MdBlock::rule:      return buildRule (width, c);
                case MdBlock::codeBlock: return buildCodeBlock (b, width, c);
            }

            return {};
        }

        inline void keyOf (juce::String& s, const std::vector<MdInline>& v)
        {
            s << '[';

            for (auto& i : v)
            {
                s << (int) i.kind << ',' << i.text.length() << ':' << i.text << i.href.length() << ':' << i.href;
                keyOf (s, i.children);
            }

            s << ']';
        }

        inline void keyOf (juce::String& s, const MdBlock& b)
        {
            s << '{' << (int) b.kind << ',' << b.level << ',' << (int) b.ordered << (int) b.task << (int) b.checked << ','
              << b.language.length() << ':' << b.language << b.source.length() << ':' << b.source;
            keyOf (s, b.inlines);

            for (auto& c : b.children)
                keyOf (s, c);

            for (auto& row : b.rows)
            {
                s << '|';

                for (auto& cell : row)
                    keyOf (s, cell);
            }

            s << '}';
        }
    }

    MdLayout::MdLayout() : tokens (&theme::tokensFor (theme::Theme::light)), ink (tokens->ink), secondaryInk (tokens->secondaryInk) {}
    MdLayout::~MdLayout() = default;

    void MdLayout::setMarkdown (const juce::String& markdown, MdProfile profile)
    {
        setContent (parseMarkdown (markdown, profile));
    }

    void MdLayout::setContent (std::vector<MdBlock> next)
    {
        blocks = std::move (next);
        keys.clear();
        natural = -1;

        for (auto& b : blocks)
        {
            juce::String k;
            layoutimpl::keyOf (k, b);
            keys.push_back (std::move (k));
        }

        // Blocks that are gone take their entries with them, so a streamed document does not grow the cache with every prefix.
        for (auto it = cache.begin(); it != cache.end();)
            it = std::find (keys.begin(), keys.end(), it->first.first) == keys.end() ? cache.erase (it) : std::next (it);

        placedWidth = -1;
    }

    void MdLayout::setTokens (const theme::Tokens& t)
    {
        setTokens (t, t.ink, t.secondaryInk);
    }

    void MdLayout::setTokens (const theme::Tokens& t, juce::Colour newInk, juce::Colour newSecondary)
    {
        if (&t != tokens || newInk != ink || newSecondary != secondaryInk)
        {
            tokens = &t;
            ink = newInk;
            secondaryInk = newSecondary;
            dropThemeCache();
        }
    }

    void MdLayout::dropThemeCache()
    {
        cache.clear();
        placed.clear();
        allLinks.clear();
        allCode.clear();
        placedWidth = -1;
        natural = -1;
    }

    void MdLayout::place (int width)
    {
        width = juce::jmax (1, width);

        if (width == placedWidth)
            return;

        // Keep this width and the one before it (so one step back in a resize drag is free); evict the rest.
        if (width != curWidth)
        {
            prevWidth = curWidth;
            curWidth = width;

            for (auto it = cache.begin(); it != cache.end();)
                it = it->first.second != curWidth && it->first.second != prevWidth ? cache.erase (it) : std::next (it);
        }

        placed.clear();
        allLinks.clear();
        allCode.clear();
        int y = 0;

        for (size_t i = 0; i < blocks.size(); ++i)
        {
            auto& slot = cache[{ keys[i], width }];

            if (slot == nullptr)
            {
                slot = std::make_shared<const layoutimpl::BlockLayout> (layoutimpl::build (blocks[i], width, context()));
                ++computed;
            }

            y += layoutimpl::gapBefore (blocks, i);

            for (auto l : slot->links)
            {
                l.bounds.translate (0.0f, (float) y);
                allLinks.push_back (std::move (l));
            }

            for (auto k : slot->codeBlocks)
            {
                k.bounds.translate (0.0f, (float) y);
                allCode.push_back (std::move (k));
            }

            placed.push_back ({ slot, y });
            y += slot->height;
        }

        totalHeight = y;
        placedWidth = width;
    }

    int MdLayout::heightFor (int width)
    {
        place (width);
        return totalHeight;
    }

    void MdLayout::paint (juce::Graphics& g, juce::Rectangle<int> area)
    {
        place (area.getWidth());
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (area);
        const auto clip = g.getClipBounds();

        for (auto& p : placed)
        {
            if (! clip.intersects (juce::Rectangle<int> (area.getX(), area.getY() + p.top, area.getWidth(), juce::jmax (1, p.layout->height))))
                continue;

            juce::Graphics::ScopedSaveState block (g);
            g.setOrigin (area.getX(), area.getY() + p.top);

            for (auto& item : p.layout->items)
            {
                if (item.codeFallback && ! paintCode)
                    continue;

                juce::Graphics::ScopedSaveState itemState (g);

                if (! item.clip.isEmpty())
                    g.reduceClipRegion (item.clip.getSmallestIntegerContainer());

                g.setColour (item.colour);

                switch (item.kind)
                {
                    case layoutimpl::Item::text: item.layout.draw (g, item.r); break;
                    case layoutimpl::Item::fill:
                        if (item.corner > 0.0f) g.fillRoundedRectangle (item.r, item.corner); else g.fillRect (item.r);
                        break;
                    case layoutimpl::Item::chip:   // inline code: a display's corner, read here so it follows the look
                        g.fillRoundedRectangle (item.r, tokens->radiusMedium);
                        g.setColour (item.colour2);
                        g.drawRoundedRectangle (item.r.reduced (0.5f), tokens->radiusMedium, 1.0f);
                        break;
                    case layoutimpl::Item::box:  g.drawRoundedRectangle (item.r.reduced (0.75f), item.corner, 1.5f); break;
                    case layoutimpl::Item::tick:
                    {
                        g.fillRoundedRectangle (item.r, item.corner);
                        juce::Path tick;
                        tick.startNewSubPath (item.r.getX() + 3.0f, item.r.getCentreY());
                        tick.lineTo (item.r.getX() + item.r.getWidth() * 0.42f, item.r.getBottom() - 4.0f);
                        tick.lineTo (item.r.getRight() - 3.0f, item.r.getY() + 4.0f);
                        g.setColour (item.colour2);
                        g.strokePath (tick, juce::PathStrokeType (1.6f));
                        break;
                    }
                }
            }
        }
    }

    std::vector<juce::Colour> MdLayout::textColours() const
    {
        std::vector<juce::Colour> out;

        for (auto& p : placed)
            for (auto& item : p.layout->items)
                if (item.kind == layoutimpl::Item::text)
                    for (auto& line : item.layout)
                        for (auto* run : line.runs)
                            out.push_back (run->colour);

        return out;
    }

    std::optional<juce::String> MdLayout::linkAt (juce::Point<float> p) const
    {
        for (auto& l : allLinks)
            if (l.bounds.contains (p))
                return l.href;

        return std::nullopt;
    }
}
