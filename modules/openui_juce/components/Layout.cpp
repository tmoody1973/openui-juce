#include "Standard.h"

#include <algorithm>

// Stack and Separator (design 6.10).
//
// SPACING SCALE (the `gap` prop), from the pinned reference package @openuidev/react-ui 0.20.3:
//   Stack's gapMap     tools/export-library/node_modules/@openuidev/react-ui/src/genui-lib/Stack/index.tsx
//                      none -> 0, xs -> var(--openui-space-xs), s -> -s, m -> -m, l -> -l, xl -> -xl, 2xl -> -2xl;
//                      an absent or unknown gap is "m" (`gapMap[props.gap || "m"] || gapMap["m"]`).
//   the token values   .../react-ui/dist/openui-defaults.css, `--openui-space-*`, all in px (no rem or em):
//
//      token   CSS variable            value
//      none    (literal "0")             0 px
//      xs      --openui-space-xs         6 px
//      s       --openui-space-s          8 px
//      m       --openui-space-m         12 px
//      l       --openui-space-l         18 px
//      xl      --openui-space-xl        24 px
//      2xl     --openui-space-2xl       36 px
//
// STACK PROPS -> juce::FlexBox. The reference renders one `display: flex` div (Stack/index.tsx):
//
//      reference CSS                         JUCE
//      flex-direction: row | column          FlexBox::Direction::row | column (default column)
//      gap: <token>                          JUCE FlexBox has no gap (juce_FlexBox.h: direction, wrap,
//                                            alignContent, alignItems, justifyContent, lineSpacing only).
//                                            The gap is an end-side margin on every item in the main axis, and the
//                                            container's main length is widened by one gap, so the last item's
//                                            margin falls outside the real container. Line breaking, free space
//                                            and justify then come out exactly as with a CSS gap.
//      flex-wrap: wrap | (unset)             Wrap::wrap | Wrap::noWrap. The cross-axis gap between wrapped
//                                            lines is applied by the Stack itself when it places the lines.
//      justify-content: flex-start           JustifyContent::flexStart
//                       center | flex-end    center | flexEnd
//                       space-between        spaceBetween (the reference sets `start` for between when wrap is on)
//                       space-around         spaceAround
//                       space-evenly         NOT in JUCE: laid out as flexStart, then each line is re-spaced by hand
//      align-items: flex-start | center |    placed by the Stack per line (cross axis), because JUCE's
//                   flex-end | stretch       alignItems cannot be combined with items measured at their laid-out width
//                   (unset = normal = stretch)
//      align-items: baseline                 NOT expressible: JUCE has no baseline alignment. Treated as start.
//
// Known limits: a column Stack with wrap never wraps (as a CSS column with auto height); text does not
// shrink below one glyph, where CSS stops at the longest word.
//
// SEPARATOR (reference .../dist/styles/separator.css):
//   `.openui-separator { background-color: var(--openui-border-default) }`, horizontal: height 1px, width 100%;
//   vertical: width 1px, height 100%. The colour is the default LookAndFeel's group-outline colour until
//   theming (Milestone 5 / R15). `decorative` only changes the ARIA role in the reference.

namespace openui::render
{
    namespace
    {
        struct LayoutGapToken
        {
            const char* name;
            int pixels;
        };

        // The table above, in code.
        constexpr LayoutGapToken layoutGapTokens[] = { { "none", 0 }, { "xs", 6 }, { "s", 8 }, { "m", 12 },
                                                       { "l", 18 }, { "xl", 24 }, { "2xl", 36 } };
        constexpr int layoutDefaultGap = 12;   // "m"

        int layoutGapPixels (const juce::String& token)
        {
            for (const auto& t : layoutGapTokens)
                if (token == t.name)
                    return t.pixels;

            return layoutDefaultGap;
        }

        enum class LayoutAlign { start, center, end, stretch, baseline };
        enum class LayoutJustify { start, center, end, between, around, evenly };

        LayoutAlign layoutAlignFrom (const juce::String& name)
        {
            if (name == "start")    return LayoutAlign::start;
            if (name == "center")   return LayoutAlign::center;
            if (name == "end")      return LayoutAlign::end;
            if (name == "baseline") return LayoutAlign::baseline;

            return LayoutAlign::stretch;   // "stretch", unset, or anything else: CSS `normal`
        }

        LayoutJustify layoutJustifyFrom (const juce::String& name)
        {
            if (name == "center")  return LayoutJustify::center;
            if (name == "end")     return LayoutJustify::end;
            if (name == "between") return LayoutJustify::between;
            if (name == "around")  return LayoutJustify::around;
            if (name == "evenly")  return LayoutJustify::evenly;

            return LayoutJustify::start;
        }

        struct LayoutSpec
        {
            bool row = false;
            int gap = layoutDefaultGap;
            LayoutAlign align = LayoutAlign::stretch;
            LayoutJustify justify = LayoutJustify::start;
            bool wrap = false;

            bool operator== (const LayoutSpec& o) const
            {
                return row == o.row && gap == o.gap && align == o.align && justify == o.justify && wrap == o.wrap;
            }
        };

        /** Where each child goes, and how tall the children are together (without any extra height
            the Stack was given). */
        struct LayoutOutcome
        {
            std::vector<juce::Rectangle<int>> bounds;
            int contentHeight = 0;
        };

        int layoutWidthOf (juce::Component& c, int maxWidth)
        {
            if (auto* r = dynamic_cast<RenderedComponent*> (&c))
                return std::max (0, r->getPreferredWidth (maxWidth));

            return c.getWidth();
        }

        int layoutHeightOf (juce::Component& c, int width)
        {
            if (auto* r = dynamic_cast<RenderedComponent*> (&c))
                return std::max (0, r->getPreferredHeight (width));

            return c.getHeight();
        }

        juce::FlexBox::JustifyContent layoutFlexJustify (LayoutJustify j)
        {
            switch (j)
            {
                case LayoutJustify::center:   return juce::FlexBox::JustifyContent::center;
                case LayoutJustify::end:      return juce::FlexBox::JustifyContent::flexEnd;
                case LayoutJustify::between:  return juce::FlexBox::JustifyContent::spaceBetween;
                case LayoutJustify::around:   return juce::FlexBox::JustifyContent::spaceAround;
                case LayoutJustify::start:
                case LayoutJustify::evenly:   break;   // evenly: placed by layoutEvenly
            }

            return juce::FlexBox::JustifyContent::flexStart;
        }

        /** space-evenly along one line: equal free space before, between (on top of the gap) and after. */
        std::vector<int> layoutEvenly (const std::vector<int>& sizes, int gap, int length)
        {
            std::vector<int> at (sizes.size(), 0);
            int used = 0;

            for (const auto s : sizes)
                used += s;

            used += gap * std::max (0, (int) sizes.size() - 1);
            const auto space = (float) std::max (0, length - used) / (float) (sizes.size() + 1);
            float x = space;

            for (size_t i = 0; i < sizes.size(); ++i)
            {
                at[i] = juce::roundToInt (x);
                x += (float) sizes[i] + (float) gap + space;
            }

            return at;
        }

        int layoutCrossOffset (LayoutAlign align, int room)
        {
            switch (align)
            {
                case LayoutAlign::center:   return room / 2;
                case LayoutAlign::end:      return room;
                case LayoutAlign::start:
                case LayoutAlign::stretch:
                case LayoutAlign::baseline: break;
            }

            return 0;
        }

        /** Row: JUCE decides widths (shrink), lines and justify; heights and the cross axis are ours. A child measured 0 wide
            renders nothing in the row (design 6.3): it is left out, so it takes no gap, and sits at 0,0 with no size. */
        LayoutOutcome layoutRow (const LayoutSpec& s, const std::vector<juce::Component*>& allKids, int width, int hintHeight)
        {
            LayoutOutcome out;
            out.bounds.resize (allKids.size());
            std::vector<juce::Component*> kids;
            std::vector<size_t> at;
            std::vector<float> measured;

            for (size_t i = 0; i < allKids.size(); ++i)
            {
                const auto natural = std::min (layoutWidthOf (*allKids[i], width), std::max (0, width));

                if (natural > 0)
                {
                    kids.push_back (allKids[i]);
                    at.push_back (i);
                    measured.push_back ((float) natural);
                }
            }

            if (kids.empty())
                return out;

            juce::FlexBox box;
            box.flexDirection = juce::FlexBox::Direction::row;
            box.flexWrap = s.wrap ? juce::FlexBox::Wrap::wrap : juce::FlexBox::Wrap::noWrap;
            box.alignContent = juce::FlexBox::AlignContent::flexStart;
            box.alignItems = juce::FlexBox::AlignItems::flexStart;
            box.justifyContent = layoutFlexJustify (s.justify);

            for (const auto natural : measured)
            {
                juce::FlexItem item;
                item.width = natural;
                item.height = 1.0f;   // lines are told apart by their row number; real heights come later
                item.margin.right = (float) s.gap;
                box.items.add (item);
            }

            box.performLayout (juce::Rectangle<float> (0.0f, 0.0f, (float) (width + s.gap), 1.0e6f));

            std::vector<int> line (kids.size(), 0), x (kids.size(), 0), w (kids.size(), 0);
            int lines = 1;

            for (size_t i = 0; i < kids.size(); ++i)
            {
                const auto& b = box.items.getReference ((int) i).currentBounds;
                line[i] = juce::roundToInt (b.getY());
                x[i] = juce::roundToInt (b.getX());
                w[i] = juce::roundToInt (b.getWidth());
                lines = std::max (lines, line[i] + 1);
            }

            if (s.justify == LayoutJustify::evenly)
            {
                for (int l = 0; l < lines; ++l)
                {
                    std::vector<size_t> members;
                    std::vector<int> sizes;

                    for (size_t i = 0; i < kids.size(); ++i)
                        if (line[i] == l)
                        {
                            members.push_back (i);
                            sizes.push_back (w[i]);
                        }

                    const auto spots = layoutEvenly (sizes, s.gap, width);

                    for (size_t m = 0; m < members.size(); ++m)
                        x[members[m]] = spots[m];
                }
            }

            std::vector<int> h (kids.size(), 0), lineHeight ((size_t) lines, 0);

            for (size_t i = 0; i < kids.size(); ++i)
            {
                h[i] = layoutHeightOf (*kids[i], w[i]);
                lineHeight[(size_t) line[i]] = std::max (lineHeight[(size_t) line[i]], h[i]);
            }

            int content = s.gap * (lines - 1);

            for (const auto lh : lineHeight)
                content += lh;

            out.contentHeight = content;

            // Height the Stack was given beyond its content: the lines share it (align-content: normal = stretch).
            const auto extra = std::max (0, hintHeight - content);

            for (int l = 0; l < lines; ++l)
                lineHeight[(size_t) l] += extra / lines + (l == lines - 1 ? extra % lines : 0);

            std::vector<int> top ((size_t) lines, 0);

            for (int l = 1; l < lines; ++l)
                top[(size_t) l] = top[(size_t) l - 1] + lineHeight[(size_t) l - 1] + s.gap;

            for (size_t i = 0; i < kids.size(); ++i)
            {
                const auto room = lineHeight[(size_t) line[i]];
                const auto height = s.align == LayoutAlign::stretch ? room : h[i];
                out.bounds[at[i]] = { x[i], top[(size_t) line[i]] + layoutCrossOffset (s.align, room - height), w[i], height };
            }

            return out;
        }

        /** Column: heights are the children's preferred heights at their width; JUCE does the main axis. A child measured
            0 high renders nothing in the column (design 6.3): it is left out, so it takes no gap, and sits at 0,0 with no size. */
        LayoutOutcome layoutColumn (const LayoutSpec& s, const std::vector<juce::Component*>& kids, int width, int hintHeight)
        {
            LayoutOutcome out;
            out.bounds.resize (kids.size());
            std::vector<int> w, h;
            std::vector<size_t> at;

            for (size_t i = 0; i < kids.size(); ++i)
            {
                const auto kidWidth = s.align == LayoutAlign::stretch ? std::max (0, width)
                                                                      : std::min (layoutWidthOf (*kids[i], width), std::max (0, width));
                const auto kidHeight = layoutHeightOf (*kids[i], kidWidth);

                if (kidHeight > 0)
                {
                    at.push_back (i);
                    w.push_back (kidWidth);
                    h.push_back (kidHeight);
                }
            }

            if (at.empty())
                return out;

            int content = s.gap * ((int) at.size() - 1);

            for (const auto kidHeight : h)
                content += kidHeight;

            out.contentHeight = content;
            const auto length = std::max (content, hintHeight);

            juce::FlexBox box;
            box.flexDirection = juce::FlexBox::Direction::column;
            box.flexWrap = juce::FlexBox::Wrap::noWrap;
            box.alignContent = juce::FlexBox::AlignContent::flexStart;
            box.alignItems = juce::FlexBox::AlignItems::flexStart;
            box.justifyContent = layoutFlexJustify (s.justify);

            for (size_t j = 0; j < at.size(); ++j)
            {
                juce::FlexItem item;
                item.width = (float) w[j];
                item.height = (float) h[j];
                item.flexShrink = 0.0f;
                item.margin.bottom = (float) s.gap;
                box.items.add (item);
            }

            box.performLayout (juce::Rectangle<float> (0.0f, 0.0f, (float) std::max (0, width), (float) (length + s.gap)));

            std::vector<int> y (at.size(), 0);

            for (size_t j = 0; j < at.size(); ++j)
                y[j] = juce::roundToInt (box.items.getReference ((int) j).currentBounds.getY());

            if (s.justify == LayoutJustify::evenly)
                y = layoutEvenly (h, s.gap, length);

            for (size_t j = 0; j < at.size(); ++j)
                out.bounds[at[j]] = { layoutCrossOffset (s.align, std::max (0, width) - w[j]), y[j], w[j], h[j] };

            return out;
        }

        /** Design 6.3: a child that renders nothing in the flow (a Modal; a Col or SelectItem placed directly in a Stack;
            an empty Stack while it streams; a hidden Callout) takes no gap either, as a React component returning null takes
            none. Told from the sizes the layout measures anyway (no height in a column, no width in a row): measuring a child
            a second time to decide made measuring exponential in the nesting depth (final review I2). */
        LayoutOutcome layoutStack (const LayoutSpec& s, const std::vector<juce::Component*>& kids, int width, int hintHeight)
        {
            return s.row ? layoutRow (s, kids, width, hintHeight) : layoutColumn (s, kids, width, hintHeight);
        }

        //==========================================================================
        class LayoutStackComponent : public RenderedComponent
        {
        public:
            void update (const ComponentProps& p, const RenderContext&) override
            {
                LayoutSpec next;
                next.row = p.props["direction"].toString() == "row";
                next.gap = layoutGapPixels (p.props["gap"].toString());
                next.align = layoutAlignFrom (p.props["align"].toString());
                next.wrap = (bool) p.props["wrap"];
                next.justify = layoutJustifyFrom (p.props["justify"].toString());

                if (next.wrap && next.justify == LayoutJustify::between)
                    next.justify = LayoutJustify::start;   // the reference: `props.wrap && justify === "between" ? "start"`

                if (! (next == spec))
                {
                    spec = next;
                    resized();
                    invalidatePreferredSize();
                }
            }

            /** Keeps JUCE's child order equal to `children` (the slot order): a child that arrives late
                (a forward reference resolved by a later statement) is moved to its place. */
            void setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children) override
            {
                for (auto& old : items)
                    if (old != nullptr && std::find (children.begin(), children.end(), old.getComponent()) == children.end())
                        removeChildComponent (old.getComponent());

                items.clear();

                for (auto* child : children)
                    if (child != nullptr)
                        items.emplace_back (child);

                std::vector<juce::Component*> kids;   // the new list, not yet all ours: liveChildren() would skip newcomers

                for (auto* child : children)
                    if (child != nullptr)
                        kids.push_back (child);

                int index = 0;

                for (auto* kid : kids)
                    if (kid->getParentComponent() != this)
                        addAndMakeVisible (kid, index++);
                    else
                        ++index;

                bool inOrder = getNumChildComponents() == (int) kids.size();

                for (size_t i = 0; inOrder && i < kids.size(); ++i)
                    inOrder = getChildComponent ((int) i) == kids[i];

                if (! inOrder)
                    for (auto* kid : kids)
                        kid->toFront (false);

                resized();
                invalidatePreferredSize();
            }

            void resized() override
            {
                if (getWidth() <= 0)
                    return;

                const auto kids = liveChildren();
                const auto outcome = layoutStack (spec, kids, getWidth(), getHeight());

                for (size_t i = 0; i < kids.size(); ++i)
                    kids[i]->setBounds (outcome.bounds[i]);
            }

            /** The laid-out height of the children plus the gaps at `width`, wrap included. */
            int getPreferredHeight (int width) override
            {
                if (width <= 0)
                    return 0;

                return layoutStack (spec, liveChildren(), width, 0).contentHeight;
            }

            /** A row is as wide as its children and gaps (at most `maxWidth`); a column as its widest child. */
            int getPreferredWidth (int maxWidth) override
            {
                int natural = 0, placed = 0;

                for (auto* kid : liveChildren())
                {
                    const auto w = layoutWidthOf (*kid, maxWidth);
                    natural = spec.row ? natural + w : std::max (natural, w);
                    placed += w > 0 ? 1 : 0;   // no gap for what renders nothing in a row (layoutRow)
                }

                if (spec.row && placed > 0)
                    natural += spec.gap * (placed - 1);

                return std::min (natural, std::max (0, maxWidth));
            }

        protected:
            std::vector<juce::Component*> liveChildren() const
            {
                std::vector<juce::Component*> kids;

                // `items` may still list a child the reconciler has already moved to another parent
                // (until this Stack's own setSlotChildren runs): never lay out what is not ours.
                for (const auto& i : items)
                    if (i != nullptr && i->getParentComponent() == this)
                        kids.push_back (i.getComponent());

                return kids;
            }

            LayoutSpec spec;

        private:
            std::vector<juce::Component::SafePointer<juce::Component>> items;
        };

        //==========================================================================
        class LayoutSeparatorComponent final : public RenderedComponent
        {
        public:
            LayoutSeparatorComponent()  { setInterceptsMouseClicks (false, false); }

            void update (const ComponentProps& p, const RenderContext&) override
            {
                const auto nextVertical = p.props["orientation"].toString() == "vertical";

                if (nextVertical != vertical)
                {
                    vertical = nextVertical;
                    repaint();
                    invalidatePreferredSize();
                }
            }

            void paint (juce::Graphics& g) override
            {
                g.fillAll (findColour (juce::GroupComponent::outlineColourId));
            }

            // Horizontal: 1 px high, as wide as it is allowed. Vertical: 1 px wide, and it gets height
            // only by stretch from the row it stands in: faithful to CSS `height: 100%` in an auto-height
            // parent, which computes to auto, so it asks for none itself.
            int getPreferredHeight (int) override      { return vertical ? 0 : 1; }
            int getPreferredWidth (int maxWidth) override  { return vertical ? 1 : std::max (0, maxWidth); }

        private:
            bool vertical = false;
        };
    }

    void registerLayoutComponents (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("Stack", { "children" }, [] { return std::make_unique<LayoutStackComponent>(); }));
        registry.add (standardComponent ("Separator", {}, [] { return std::make_unique<LayoutSeparatorComponent>(); }));
    }
}
