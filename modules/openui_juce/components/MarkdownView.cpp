#include "MarkdownView.h"

#include <cmath>

namespace openui::render
{
    // Named, not anonymous: MarkdownView::Laid holds these, and a member of a class with external linkage must
    // not have a type with internal linkage.
    namespace markdownview
    {
        using lang::MdBlock;
        using lang::MdInline;

        // Colour classes. A run's colour is a stand-in that names its class, so a layout is independent of the
        // LookAndFeel: paint() gives each run its real colour.
        enum class Ink { text, link, secondary };

        juce::Colour mdStandIn (Ink ink)  { return juce::Colour ((juce::uint32) (0xff000001u + (juce::uint32) ink)); }

        Ink mdInkOf (juce::Colour c)
        {
            const auto n = (int) (c.getARGB() & 0xffu) - 1;
            return n == 1 ? Ink::link : n == 2 ? Ink::secondary : Ink::text;
        }

        struct Span
        {
            enum class Kind { link, strike, code };
            Kind kind;
            juce::Range<int> range;   // characters of the box's string
            int link = -1;            // Laid::links index
        };

        /** One run of text laid out by TextLayout, each line placed on a line box. */
        struct TextBox
        {
            juce::AttributedString string;
            int length = 0;   // characters appended
            std::vector<Span> spans;
            juce::TextLayout layout;
            std::vector<std::vector<Ink>> inks;   // each run's colour class, by line
            juce::Rectangle<int> area;   // in the view
            int lineBox = 24;
            juce::Justification justification = juce::Justification::topLeft;

            void layOut (int width)
            {
                string.setWordWrap (juce::AttributedString::byWord);
                string.setJustification (justification);
                layout.createLayout (string, (float) std::max (1, width));
                inks.clear();

                for (int k = 0; k < layout.getNumLines(); ++k)
                {
                    auto& line = layout.getLine (k);
                    const auto glyphs = line.ascent + line.descent;
                    line.lineOrigin.y = (float) (k * lineBox) + ((float) lineBox - glyphs) / 2.0f + line.ascent;

                    auto& lineInks = inks.emplace_back();

                    for (const auto* run : line.runs)
                        lineInks.push_back (mdInkOf (run->colour));
                }

                area.setSize (std::max (1, width), layout.getNumLines() * lineBox);
            }

            juce::Point<float> origin() const
            {
                const auto box = area.toFloat();
                return justification.appliedToRectangle (juce::Rectangle<float> (layout.getWidth(), layout.getHeight()), box)
                    .getPosition()
                    .withY (box.getY());
            }

            /** Calls `fn (line, x0, x1, character)` for every glyph, in view coordinates. Glyphs and characters of a
                run are matched in proportion (a ligature or a combining mark makes them differ). */
            template <typename Fn>
            void forEachGlyph (Fn&& fn) const
            {
                const auto o = origin();

                for (int k = 0; k < layout.getNumLines(); ++k)
                {
                    const auto& line = layout.getLine (k);

                    for (const auto* run : line.runs)
                    {
                        const auto n = run->glyphs.size();

                        for (int j = 0; j < n; ++j)
                        {
                            const auto& glyph = run->glyphs.getReference (j);
                            const auto x0 = o.x + line.lineOrigin.x + glyph.anchor.x;
                            const auto character = run->stringRange.getStart() + j * run->stringRange.getLength() / std::max (1, n);
                            fn (k, x0, x0 + glyph.width, character);
                        }
                    }
                }
            }

            juce::Range<float> lineY (int k) const
            {
                const auto& line = layout.getLine (k);
                const auto baseline = (float) area.getY() + line.lineOrigin.y;
                return { baseline - line.ascent, baseline + line.descent };
            }

            /** The x extent a span takes on each line it is on. */
            std::map<int, juce::Range<float>> extents (const Span& span) const
            {
                std::map<int, juce::Range<float>> out;

                forEachGlyph ([&] (int line, float x0, float x1, int character)
                {
                    if (! span.range.contains (character))
                        return;

                    auto [it, fresh] = out.try_emplace (line, x0, x1);

                    if (! fresh)
                        it->second = it->second.getUnionWith ({ x0, x1 });
                });

                return out;
            }
        };

        struct Piece
        {
            enum class Kind { text, code, rule, table };
            Kind kind = Kind::text;
            int x = 0, top = 0, width = 0, height = 0, gap = 0;
            std::vector<TextBox> boxes;   // text and code: one; table: one per cell, row by row
            int columns = 0;
            std::vector<int> rowBottoms;  // table: the y of each row's lower edge, relative to top

            enum class Marker { none, disc, circle, square, number, taskOpen, taskDone };
            Marker marker = Marker::none;
            juce::String number;
            std::vector<std::pair<int, int>> bars;   // quote bars: x, quote id
        };
    }

    using namespace markdownview;

    struct MarkdownView::Laid
    {
        struct Link
        {
            juce::String url, text;
        };

        std::vector<Piece> pieces;
        std::vector<Link> links;
        int height = 0;
    };

    namespace
    {
        constexpr int mdListIndent = 20, mdQuoteBar = 4, mdQuoteIndent = 20, mdCodePad = 12, mdCellPadX = 8, mdCellPadY = 6;

        juce::Font mdMono (const juce::Font& like)
        {
            return juce::Font (juce::FontOptions()
                                   .withName (juce::Font::getDefaultMonospacedFontName())
                                   .withPointHeight (like.getHeightInPoints()));
        }

        juce::String mdInlinePlain (const std::vector<MdInline>& inlines)
        {
            lang::MarkdownDocument d;
            d.blocks.emplace_back().inlines = inlines;
            return lang::markdownPlainText (d);
        }

        /** Turns blocks into pieces at one width, with the reference's margins collapsed between them. */
        class Builder
        {
        public:
            Builder (const MarkdownView::Typography& t, int w, MarkdownView::Laid& l) : type (t), width (w), laid (l) {}

            void blocks (const std::vector<MdBlock>& list, bool tight)
            {
                for (size_t k = 0; k < list.size(); ++k)
                {
                    block (list[k], tight);
                    pending = marginBelow (list[k], k + 1 < list.size() ? &list[k + 1] : nullptr, tight);
                }
            }

            void finish()
            {
                int y = 0;

                for (auto& p : laid.pieces)
                {
                    y += p.gap;
                    p.top = y;

                    for (auto& b : p.boxes)
                        b.area.translate (p.x, y);

                    y += p.height;
                }

                laid.height = y;
            }

        private:
            static int marginBelow (const MdBlock& b, const MdBlock* next, bool tight)
            {
                using K = MdBlock::Kind;
                const auto nextKind = next != nullptr ? next->kind : K::rule;
                const bool nextIsList = next != nullptr && (nextKind == K::bulletList || nextKind == K::orderedList);

                switch (b.kind)
                {
                    case K::paragraph:    return tight ? 0 : nextKind == K::paragraph && next != nullptr ? 18 : nextIsList ? 8 : 0;
                    case K::heading:      return next != nullptr && nextKind == K::paragraph ? 8 : 18;
                    case K::bulletList:   return 24;
                    case K::orderedList:  return 20;
                    case K::code:
                    case K::math:         return 8;
                    case K::rule:         return 48;
                    case K::quote:        return 25;
                    case K::table:        return 20;
                    case K::item:         return 8;
                }

                return 0;
            }

            int marginAbove (const MdBlock& b) const
            {
                using K = MdBlock::Kind;

                switch (b.kind)
                {
                    case K::code:
                    case K::math:         return 8;
                    case K::rule:         return 48;
                    case K::quote:        return 25;
                    case K::bulletList:
                    case K::orderedList:  return listDepth > 0 ? 8 : 0;
                    case K::paragraph:
                    case K::heading:
                    case K::item:
                    case K::table:        return 0;
                }

                return 0;
            }

            void block (const MdBlock& b, bool tight)
            {
                using K = MdBlock::Kind;
                carryTop = std::max (carryTop, marginAbove (b));

                switch (b.kind)
                {
                    case K::paragraph:    textPiece (b.inlines, type.body, type.bodyLine); break;
                    case K::heading:      textPiece (b.inlines, type.heading, type.headingLine); break;
                    case K::code:         codePiece (b.literal, true); break;
                    case K::math:         codePiece (b.literal, false); break;
                    case K::rule:         { Piece p; p.kind = Piece::Kind::rule; p.height = 1; add (std::move (p)); break; }
                    case K::table:        tablePiece (b); break;
                    case K::quote:        quote (b); break;
                    case K::bulletList:
                    case K::orderedList:  list (b); break;
                    case K::item:         blocks (b.children, tight); break;
                }
            }

            void quote (const MdBlock& b)
            {
                bars.emplace_back (x, ++quotes);
                x += mdQuoteIndent;
                ++italic;
                blocks (b.children, false);
                --italic;
                x -= mdQuoteIndent;
                bars.pop_back();
            }

            void list (const MdBlock& b)
            {
                ++listDepth;
                x += mdListIndent;

                for (size_t k = 0; k < b.children.size(); ++k)
                {
                    const auto& item = b.children[k];

                    if (item.task >= 0)
                        marker = item.task == 1 ? Piece::Marker::taskDone : Piece::Marker::taskOpen;
                    else if (b.kind == MdBlock::Kind::orderedList)
                        marker = Piece::Marker::number, number = juce::String (b.start + (int) k) + ".";
                    else
                        marker = listDepth == 1 ? Piece::Marker::disc : listDepth == 2 ? Piece::Marker::circle : Piece::Marker::square;

                    if (item.children.empty())
                        textPiece ({}, type.body, type.bodyLine, true);
                    else
                        blocks (item.children, b.tight);

                    if (k + 1 < b.children.size())
                        pending = 8;
                }

                x -= mdListIndent;
                --listDepth;
            }

            void add (Piece p)
            {
                p.gap = pending < 0 ? 0 : std::max (pending, carryTop);
                pending = carryTop = 0;
                p.x = x;
                p.width = std::max (1, width - x);
                p.bars = bars;
                p.marker = std::exchange (marker, Piece::Marker::none);
                p.number = std::exchange (number, {});
                laid.pieces.push_back (std::move (p));
            }

            struct Style
            {
                bool bold = false, italic = false, mono = false;
                Ink ink = Ink::text;
            };

            void append (TextBox& box, const juce::String& text, const juce::Font& base, Style s)
            {
                if (text.isEmpty())
                    return;

                auto font = s.mono ? mdMono (base) : base;

                if (s.bold)
                    font.setBold (true);

                if (s.italic)
                    font.setItalic (true);

                box.string.append (text, font, mdStandIn (s.ink));
                box.length += text.length();
            }

            void inlines (TextBox& box, const std::vector<MdInline>& list, const juce::Font& base, Style s)
            {
                for (const auto& n : list)
                {
                    const auto start = box.length;

                    switch (n.kind)
                    {
                        case MdInline::Kind::text:       append (box, n.text, base, s); break;
                        case MdInline::Kind::softBreak:  append (box, " ", base, s); break;
                        case MdInline::Kind::hardBreak:  append (box, "\n", base, s); break;
                        case MdInline::Kind::emphasis:   { auto t = s; t.italic = true; inlines (box, n.children, base, t); break; }
                        case MdInline::Kind::strong:     { auto t = s; t.bold = true; inlines (box, n.children, base, t); break; }
                        case MdInline::Kind::strike:
                            inlines (box, n.children, base, s);
                            box.spans.push_back ({ Span::Kind::strike, { start, box.length } });
                            break;
                        case MdInline::Kind::code:
                        case MdInline::Kind::math:
                        {
                            auto t = s;
                            t.mono = true;
                            append (box, n.text, base, t);

                            if (n.kind == MdInline::Kind::code)
                                box.spans.push_back ({ Span::Kind::code, { start, box.length } });

                            break;
                        }
                        case MdInline::Kind::link:
                        {
                            auto t = s;
                            t.ink = Ink::link;
                            inlines (box, n.children, base, t);
                            laid.links.push_back ({ n.text, mdInlinePlain (n.children) });
                            box.spans.push_back ({ Span::Kind::link, { start, box.length }, (int) laid.links.size() - 1 });
                            break;
                        }
                        case MdInline::Kind::image:
                        {
                            // Images are Milestone 4: the alt text stands in for one.
                            auto t = s;
                            t.italic = true;
                            t.ink = Ink::secondary;
                            inlines (box, n.children, base, t);
                            break;
                        }
                    }
                }
            }

            void textPiece (const std::vector<MdInline>& content, const juce::Font& font, int lineBox, bool keepEmpty = false)
            {
                Piece p;
                TextBox box;
                box.lineBox = lineBox;
                Style s;
                s.italic = italic > 0;
                inlines (box, content, font, s);

                if (box.length == 0 && keepEmpty)
                    append (box, " ", font, s);

                const auto w = std::max (1, width - x);
                box.layOut (w);
                p.height = box.area.getHeight();
                p.boxes.push_back (std::move (box));
                add (std::move (p));
            }

            void codePiece (const juce::String& literal, bool isCode)
            {
                Piece p;
                p.kind = isCode ? Piece::Kind::code : Piece::Kind::text;
                TextBox box;
                box.lineBox = type.bodyLine;
                box.justification = isCode ? juce::Justification::topLeft : juce::Justification::centredTop;
                append (box, literal.isEmpty() ? juce::String (" ") : literal, type.body, { false, false, true, Ink::text });

                const auto pad = isCode ? mdCodePad : 0;
                box.layOut (std::max (1, width - x - 2 * pad));
                box.area.translate (pad, pad);
                p.height = box.area.getHeight() + 2 * pad;
                p.boxes.push_back (std::move (box));
                add (std::move (p));
            }

            void tablePiece (const MdBlock& b)
            {
                Piece p;
                p.kind = Piece::Kind::table;
                p.columns = (int) b.aligns.size();

                if (p.columns == 0)
                    return;

                const auto total = std::max (p.columns, width - x);
                int y = 0;

                for (size_t r = 0; r < b.rows.size(); ++r)
                {
                    int rowHeight = type.bodyLine;
                    const auto first = p.boxes.size();

                    for (int c = 0; c < p.columns; ++c)
                    {
                        const auto x0 = total * c / p.columns, x1 = total * (c + 1) / p.columns;
                        TextBox box;
                        box.lineBox = type.bodyLine;
                        const auto align = b.aligns[(size_t) c];
                        box.justification = align == MdBlock::Align::centre ? juce::Justification::centredTop
                                          : align == MdBlock::Align::right  ? juce::Justification::topRight
                                                                            : juce::Justification::topLeft;
                        Style s;
                        s.bold = r == 0;

                        if ((size_t) c < b.rows[r].size())
                            inlines (box, b.rows[r][(size_t) c], type.body, s);

                        box.layOut (std::max (1, x1 - x0 - 2 * mdCellPadX));
                        box.area.setPosition (x0 + mdCellPadX, y + mdCellPadY);
                        rowHeight = std::max (rowHeight, box.area.getHeight());
                        p.boxes.push_back (std::move (box));
                    }

                    for (auto k = first; k < p.boxes.size(); ++k)
                        p.boxes[k].area.setHeight (rowHeight);

                    y += rowHeight + 2 * mdCellPadY + 1;
                    p.rowBottoms.push_back (y);
                }

                p.height = y;
                add (std::move (p));
            }

            const MarkdownView::Typography& type;
            const int width;
            MarkdownView::Laid& laid;
            int pending = -1, carryTop = 0, x = 0, italic = 0, quotes = 0, listDepth = 0;
            std::vector<std::pair<int, int>> bars;
            Piece::Marker marker = Piece::Marker::none;
            juce::String number;
        };
    }

    //==================================================================================================================
    MarkdownView::MarkdownView()
    {
        setOpaque (false);
    }

    MarkdownView::~MarkdownView() = default;

    bool MarkdownView::setMarkdown (const juce::String& text, lang::MarkdownProfile p)
    {
        if (parsed && text == source && p == profile)
            return false;

        source = text;
        profile = p;
        parsed = true;
        auto next = lang::parseMarkdown (text, p);

        if (next == doc)
            return false;

        doc = std::move (next);
        invalidate();
        return true;
    }

    bool MarkdownView::setTypography (const Typography& t)
    {
        if (t.body == type.body && t.heading == type.heading && t.bodyLine == type.bodyLine && t.headingLine == type.headingLine)
            return false;

        type = t;
        invalidate();
        return true;
    }

    void MarkdownView::setInkAlpha (float alpha)
    {
        if (! juce::exactlyEqual (alpha, inkAlpha))
        {
            inkAlpha = alpha;
            repaint();
        }
    }

    void MarkdownView::invalidate()
    {
        cache.clear();
        hoveredLink = -1;
        repaint();
    }

    MarkdownView::Laid& MarkdownView::laidAt (int width)
    {
        width = std::max (1, width);

        if (auto found = cache.find (width); found != cache.end())
            return *found->second;

        if (cache.size() >= 4)
            cache.clear();   // a few widths are measured per pass (natural, the panel's, a row's share)

        auto laid = std::make_unique<Laid>();
        Builder builder (type, width, *laid);
        builder.blocks (doc.blocks, false);
        builder.finish();
        return *cache.emplace (width, std::move (laid)).first->second;
    }

    int MarkdownView::heightForWidth (int width)
    {
        return doc.blocks.empty() ? 0 : laidAt (width).height;
    }

    int MarkdownView::naturalWidth()
    {
        if (doc.blocks.empty())
            return 0;

        float widest = 0.0f;

        for (const auto& p : laidAt (1 << 20).pieces)
            for (const auto& b : p.boxes)
                for (int k = 0; k < b.layout.getNumLines(); ++k)
                    widest = std::max (widest, (float) p.x + b.layout.getLine (k).getLineBoundsX().getEnd());

        return (int) std::ceil (widest) + 1;
    }

    std::vector<MarkdownView::LinkArea> MarkdownView::linkAreas()
    {
        std::vector<LinkArea> out;
        auto& laid = laidAt (getWidth());

        for (const auto& p : laid.pieces)
            for (const auto& b : p.boxes)
                for (const auto& span : b.spans)
                    if (span.kind == Span::Kind::link)
                        for (const auto& [line, xs] : b.extents (span))
                        {
                            const auto ys = b.lineY (line);
                            out.push_back ({ laid.links[(size_t) span.link].url, laid.links[(size_t) span.link].text,
                                             { xs.getStart(), ys.getStart(), xs.getLength(), ys.getLength() } });
                        }

        return out;
    }

    int MarkdownView::linkAt (juce::Point<float> where)
    {
        auto& laid = laidAt (getWidth());

        for (const auto& p : laid.pieces)
            for (const auto& b : p.boxes)
                for (const auto& span : b.spans)
                    if (span.kind == Span::Kind::link)
                        for (const auto& [line, xs] : b.extents (span))
                            if (xs.contains (where.x) && b.lineY (line).contains (where.y))
                                return span.link;

        return -1;
    }

    void MarkdownView::mouseMove (const juce::MouseEvent& e)
    {
        const auto link = onLinkClicked != nullptr ? linkAt (e.position) : -1;
        setMouseCursor (link >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);

        if (std::exchange (hoveredLink, link) != link)
            repaint();
    }

    void MarkdownView::mouseExit (const juce::MouseEvent&)
    {
        if (std::exchange (hoveredLink, -1) != -1)
            repaint();
    }

    void MarkdownView::mouseUp (const juce::MouseEvent& e)
    {
        if (onLinkClicked == nullptr || ! e.mouseWasClicked())
            return;

        const auto link = linkAt (e.position);

        if (link < 0)
            return;

        const auto& laid = laidAt (getWidth());
        const auto chosen = laid.links[(size_t) link];
        onLinkClicked (chosen.url, chosen.text);   // may delete this view: touch nothing after
    }

    void MarkdownView::paint (juce::Graphics& g)
    {
        if (doc.blocks.empty())
            return;

        auto& laid = laidAt (getWidth());
        const auto ink = findColour (juce::Label::textColourId).withMultipliedAlpha (inkAlpha);
        const auto linkInk = findColour (juce::HyperlinkButton::textColourId).withMultipliedAlpha (inkAlpha);
        const auto secondary = ink.withMultipliedAlpha (0.65f);
        const auto box = findColour (juce::TextEditor::backgroundColourId).withMultipliedAlpha (inkAlpha);
        const auto line = findColour (juce::GroupComponent::outlineColourId).withMultipliedAlpha (inkAlpha);
        const Piece* previous = nullptr;

        auto colourFor = [&] (Ink i) { return i == Ink::link ? linkInk : i == Ink::secondary ? secondary : ink; };

        for (auto& p : laid.pieces)
        {
            const juce::Rectangle<int> area (p.x, p.top, p.width, p.height);

            for (const auto& [barX, id] : p.bars)
            {
                auto top = p.top;

                if (previous != nullptr)
                    for (const auto& [prevX, prevId] : previous->bars)
                        if (prevId == id)
                            top = previous->top + previous->height;

                g.setColour (ink.withMultipliedAlpha (0.7f));
                g.fillRect (barX, top, mdQuoteBar, p.top + p.height - top);
            }

            if (p.kind == Piece::Kind::rule)
            {
                g.setColour (line);
                g.fillRect (area.withHeight (1));
            }
            else if (p.kind == Piece::Kind::code)
            {
                g.setColour (box);
                g.fillRoundedRectangle (area.toFloat(), 8.0f);
            }
            else if (p.kind == Piece::Kind::table)
            {
                g.setColour (line);

                for (size_t r = 0; r + 1 < p.rowBottoms.size(); ++r)
                    g.fillRect (p.x, p.top + p.rowBottoms[r] - 1, p.width, 1);
            }

            if (p.marker != Piece::Marker::none && ! p.boxes.empty())
            {
                const auto& first = p.boxes.front();
                const auto mid = first.layout.getNumLines() > 0 ? first.lineY (0).getStart() + first.lineY (0).getLength() / 2.0f
                                                                : (float) first.area.getCentreY();
                const auto right = (float) p.x - 6.0f;
                g.setColour (secondary);

                switch (p.marker)
                {
                    case Piece::Marker::disc:    g.fillEllipse (right - 6.0f, mid - 3.0f, 6.0f, 6.0f); break;
                    case Piece::Marker::circle:  g.drawEllipse (right - 6.0f, mid - 3.0f, 6.0f, 6.0f, 1.0f); break;
                    case Piece::Marker::square:  g.fillRect (right - 6.0f, mid - 3.0f, 6.0f, 6.0f); break;
                    case Piece::Marker::taskOpen:
                    case Piece::Marker::taskDone:
                    {
                        const juce::Rectangle<float> tick (right - 12.0f, mid - 6.0f, 12.0f, 12.0f);
                        g.drawRoundedRectangle (tick, 2.0f, 1.0f);

                        if (p.marker == Piece::Marker::taskDone)
                        {
                            juce::Path mark;
                            mark.startNewSubPath (tick.getX() + 2.5f, tick.getCentreY());
                            mark.lineTo (tick.getX() + 5.0f, tick.getBottom() - 3.0f);
                            mark.lineTo (tick.getRight() - 2.5f, tick.getY() + 3.0f);
                            g.strokePath (mark, juce::PathStrokeType (1.5f));
                        }

                        break;
                    }
                    case Piece::Marker::number:
                        g.setFont (type.body);
                        g.drawText (p.number, juce::Rectangle<float> (right - 60.0f, mid - 12.0f, 60.0f, 24.0f),
                                    juce::Justification::centredRight, false);
                        break;
                    case Piece::Marker::none:
                        break;
                }
            }

            for (auto& b : p.boxes)
            {
                for (const auto& span : b.spans)
                    if (span.kind == Span::Kind::code)
                        for (const auto& [lineIndex, xs] : b.extents (span))
                        {
                            const auto ys = b.lineY (lineIndex);
                            g.setColour (box);
                            g.fillRoundedRectangle (xs.getStart() - 2.0f, ys.getStart() - 1.0f, xs.getLength() + 4.0f,
                                                    ys.getLength() + 2.0f, 4.0f);
                        }

                for (int k = 0; k < b.layout.getNumLines(); ++k)
                {
                    auto& runs = b.layout.getLine (k).runs;

                    for (int r = 0; r < runs.size(); ++r)
                        runs[r]->colour = colourFor (b.inks[(size_t) k][(size_t) r]);
                }

                b.layout.draw (g, b.area.toFloat());

                for (const auto& span : b.spans)
                {
                    const bool strike = span.kind == Span::Kind::strike;

                    if (! strike && ! (span.kind == Span::Kind::link && span.link == hoveredLink))
                        continue;

                    for (const auto& [lineIndex, xs] : b.extents (span))
                    {
                        const auto& l = b.layout.getLine (lineIndex);
                        const auto baseline = (float) b.area.getY() + l.lineOrigin.y;
                        g.setColour (strike ? ink : linkInk);
                        g.fillRect (xs.getStart(), strike ? baseline - l.ascent * 0.3f : baseline + 2.0f, xs.getLength(), 1.0f);
                    }
                }
            }

            previous = &p;
        }
    }
}
