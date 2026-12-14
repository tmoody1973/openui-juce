#include "Standard.h"
#include "Shared.h"

// ListBlock, ListItem, EntityList, Steps and StepsItem (Milestone 4, task 4). Reference behaviour:
// docs/plans/research/m4-reference-behaviour.md sections 8, 9 and 14 (OpenUI react-ui 0.20.3). The unity build lists
// TextComponents.cpp and Cards.cpp first, so the rows reuse TextBlock and TextRun.
//
// LISTBLOCK / LISTITEM: in the reference a ListItem renders nothing and the ListBlock draws every row. Here each ListItem
// is a mounted child that draws its own row, and the ListBlock (the "parent reads its children through an accessor"
// pattern) reads each child's subtitle, decides `listHasSubtitle` (any item has one) and tells every child where it stands:
// its index, whether it is last, the variant, the size. A child whose own props change tells its parent (LsRowHost), which
// settles all rows again. The indicator is 40 x 40 (small 36) with a subtitle anywhere in the block, else 24 x 24 (small 20).
// The `number` variant writes index + 1 in it; the `image` variant leaves it empty: the picture itself needs the image
// cache of the Image task, so until then the indicator box is what an image row shows (design 6.1: an item with no image
// shows the box too). Only an item with an `action` is clickable, and not while a reply streams (a Button is disabled then too): a click runs `runtime->trigger (title, "", action)`, the
// path a Button takes, with the item's title as the label; the row then gets a chevron, the optional `actionLabel`, a
// hover tint and a 1 px divider (not under the last row). Enter and Space also run the action: the reference has
// `role=button` and `tabIndex 0` but no key handler, a gap this renderer does not copy (accessibility basics).
//
// ENTITYLIST: rows of two cells, each flex 1 (so half the width), the right cell right-aligned and heavy, 12 px above and
// below, a divider under every row but the last. `header` and `footer` count only for size `default` (the schema refuses
// them with `small`, the component ignores them): the header is in the secondary colour, the footer's right cell large and
// heavy. Cell markdown is Milestone 5; cells are plain text here.
//
// STEPS / STEPSITEM: the same arrangement as the list: a 24 px numbered badge with a 1 px connector down to the next
// badge (hidden on the last), 12 px between the badge and the text, 18 px below every step but the last. The title is
// heavy and secondary-coloured, `details` plain text (markdown is Milestone 5).

namespace openui::render
{
    namespace
    {
        //======================================================================
        /** Where a row stands in its column; the column tells each row on every settle. */
        struct LsPlace
        {
            int index = 0;
            bool last = true, imageVariant = false, small = false, hasSubtitle = false;

            bool operator== (const LsPlace&) const = default;
        };

        /** A row of a ListBlock or Steps. */
        struct LsRow
        {
            virtual ~LsRow() = default;
            virtual bool rowHasSubtitle() const = 0;
            virtual void setPlace (const LsPlace&) = 0;
        };

        /** The column around the rows: told when one of them changed its own props. */
        struct LsRowHost
        {
            virtual ~LsRowHost() = default;
            virtual void rowChanged() = 0;
        };

        juce::String lsText (const juce::var& v)
        {
            return v.isVoid() ? juce::String() : lang::toJsString (v);
        }


        /** Idempotent: the colour is rebuilt from the look and feel's, not from what an earlier call set. */
        void lsFade (ToneLabel& label, bool faded)
        {
            if (faded)   label.setSecondary();
            else         label.clearTone();
        }

        //======================================================================
        /** A column of rows, one below the other, `rowGap` apart. */
        class LsColumn : public RenderedComponent, public LsRowHost
        {
        public:
            void setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children) override
            {
                remountSlot (*this, mounted, children);
                rowChanged();
            }

            void rowChanged() override
            {
                settle();
                resized();
                invalidatePreferredSize();
            }

            void resized() override
            {
                int y = 0;

                for (const auto& row : liveRows())
                {
                    const auto height = row.component->getPreferredHeight (getWidth());
                    row.component->setBounds (0, y, getWidth(), height);
                    y += height + rowGap();
                }
            }

            int getPreferredHeight (int width) override
            {
                int total = 0, shown = 0;

                for (const auto& row : liveRows())
                    total += (shown++ > 0 ? rowGap() : 0) + row.component->getPreferredHeight (width);

                return total;
            }

            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        protected:
            struct LiveRow
            {
                RenderedComponent* component;
                LsRow* row;
            };

            /** The mounted children that are rows, in slot order (anything else is not laid out). */
            std::vector<LiveRow> liveRows() const
            {
                std::vector<LiveRow> rows;

                for (const auto& m : mounted)
                    if (m != nullptr && m->getParentComponent() == this)
                        if (auto* component = dynamic_cast<RenderedComponent*> (m.getComponent()))
                            if (auto* row = dynamic_cast<LsRow*> (component))
                                rows.push_back ({ component, row });

                return rows;
            }

            virtual int rowGap() const = 0;
            virtual LsPlace placeOf (int index, bool last, bool anySubtitle) const = 0;

            void settle()
            {
                const auto rows = liveRows();
                bool anySubtitle = false;

                for (const auto& r : rows)
                    anySubtitle = anySubtitle || r.row->rowHasSubtitle();

                for (size_t i = 0; i < rows.size(); ++i)
                    rows[i].row->setPlace (placeOf ((int) i, i + 1 == rows.size(), anySubtitle));
            }

        private:
            std::vector<juce::Component::SafePointer<juce::Component>> mounted;
        };

        //======================================================================
        constexpr int lsBigIndicator[] = { 40, 36 }, lsPlainIndicator[] = { 24, 20 };   // [small]
        constexpr float lsBigRadius = 8.0f, lsPlainRadius = 6.0f, lsHoverScale = 1.1f;
        constexpr int lsListItemGap[] = { 12, 8 }, lsChevron = 16, lsActionGap = 8, lsClickablePad = 12;

        class LsListItem final : public TextBlock, public LsRow, public RowMarker
        {
        public:
            LsListItem()  : TextBlock ({ textBodyDefault, textBodyDefault }, 0, 0)
            {
                setWantsKeyboardFocus (false);
            }

            bool rowHasSubtitle() const override  { return runs[1]->text.isNotEmpty(); }

            juce::String markerText() const override  { return place.imageVariant ? juce::String() : juce::String (place.index + 1); }

            juce::Rectangle<int> markerBounds() const override  { return { 0, 0, indicator(), indicator() }; }

            void setPlace (const LsPlace& next) override
            {
                if (next == place)
                    return;

                place = next;
                refresh();
            }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                runtime = ctx.runtime;
                streaming = ctx.streaming;   // as Button (applyContext): nothing runs while a reply streams, after end() it does
                runs[0]->setText (lsText (p.props["title"]));
                runs[1]->setText (lsText (p.props["subtitle"]));
                runs[0]->present = runs[0]->text.isNotEmpty();
                runs[1]->present = runs[1]->text.isNotEmpty();
                actionLabel = lsText (p.props["actionLabel"]);
                action = p.props["action"];
                clickable = lang::asAction (action) != nullptr;

                refresh();

                if (auto* host = dynamic_cast<LsRowHost*> (getParentComponent()))
                    host->rowChanged();   // a subtitle may have appeared or gone: the other rows' indicators follow
            }

            void paint (juce::Graphics& g) override
            {
                const auto size = (float) indicator();
                const bool lit = hovered && live();
                auto box = juce::Rectangle<float> (0.0f, 0.0f, size, size);

                if (lit)
                    box = box.withSizeKeepingCentre (size * lsHoverScale, size * lsHoverScale);

                const auto& t = theme::themeOf (*this);   // the sunk indicator: `ground`, and `functionKey` (a step darker) under the pointer
                g.setColour (lit ? t.functionKey : t.ground);
                g.fillRoundedRectangle (box, place.hasSubtitle ? lsBigRadius : lsPlainRadius);

                if (! place.imageVariant)
                {
                    g.setColour (runs[0]->label.findColour (juce::Label::textColourId));
                    g.setFont (textFontFor ({ place.hasSubtitle ? 14.0f : 12.0f, false, 1.0f }));
                    g.drawText (markerText(), box, juce::Justification::centred, false);
                }

                if (! clickable)
                    return;

                const auto content = contentHeight();
                const auto chevronBox = juce::Rectangle<int> (getWidth() - lsChevron, (content - lsChevron) / 2, lsChevron, lsChevron);

                if (chevron != nullptr)
                    chevron->drawWithin (g, chevronBox.toFloat(), juce::RectanglePlacement::centred, 1.0f);

                if (actionLabel.isNotEmpty())
                {
                    g.setColour (runs[0]->label.findColour (juce::Label::textColourId));
                    g.setFont (actionFont());
                    g.drawText (actionLabel, juce::Rectangle<int> (0, 0, chevronBox.getX() - lsActionGap, content),
                                juce::Justification::centredRight, true);
                }

                if (! place.last)
                {
                    g.setColour (theme::themeOf (*this).hairline);
                    g.fillRect (0, getHeight() - 1, getWidth(), 1);
                }
            }

            int getPreferredHeight (int width) override
            {
                return std::max (indicator(), TextBlock::getPreferredHeight (width)) + extraBelow();
            }

            void mouseEnter (const juce::MouseEvent&) override  { setHovered (true); }
            void mouseExit (const juce::MouseEvent&) override   { setHovered (false); }

            void mouseUp (const juce::MouseEvent& e) override
            {
                if (live() && ! e.mouseWasDraggedSinceMouseDown() && getLocalBounds().contains (e.getPosition()))
                    activate();
            }

            bool keyPressed (const juce::KeyPress& key) override
            {
                if (live() && (key == juce::KeyPress::returnKey || key == juce::KeyPress::spaceKey))
                {
                    activate();
                    return true;
                }

                return false;
            }

        private:
            /** Whether a click or Enter runs the action: it has one, and no reply is streaming. `clickable` alone still shapes the
                row (chevron, padding, divider), so a row does not change size when the stream ends. */
            bool live() const  { return clickable && ! streaming; }

            int indicator() const
            {
                return (place.hasSubtitle ? lsBigIndicator : lsPlainIndicator)[place.small ? 1 : 0];
            }

            int extraBelow() const  { return clickable ? lsClickablePad + (place.last ? 0 : 1) : 0; }

            int contentHeight() const  { return std::max (indicator(), getHeight() - extraBelow()); }

            juce::Font actionFont() const  { return textFontFor (place.small ? textBodySm : textBodyDefault); }

            void setHovered (bool now)
            {
                if (hovered != now)
                {
                    hovered = now;
                    repaint();
                }
            }

            /** The chevron follows the look's text colour: `update` runs before the row has a parent, and JUCE sends no
                lookAndFeelChanged for that, so it is re-tinted from both hooks (replaceColour, so it is idempotent). */
            void retintChevron()
            {
                const auto ink = findColour (juce::Label::textColourId);

                if (chevron == nullptr || ink == chevronInk)
                    return;

                chevron->replaceColour (chevronInk, ink);
                chevronInk = ink;
                repaint();
            }

            void lookAndFeelChanged() override      { retintChevron(); }
            void parentHierarchyChanged() override  { retintChevron(); }

            /** After the place, the text or the action changed: styles, insets, cursor and the chevron, then layout. */
            void refresh()
            {
                const auto& style = place.small ? textBodySm : textBodyDefault;

                for (auto& run : runs)
                    if (! run->hasStyle (style))
                        run->setStyle (style);

                lsFade (runs[1]->label, true);
                contentLeft = indicator() + lsListItemGap[place.small ? 1 : 0];
                contentRight = 0;

                if (clickable)
                {
                    contentRight = lsChevron + lsActionGap;

                    if (actionLabel.isNotEmpty())
                        contentRight += (int) std::ceil (juce::GlyphArrangement::getStringWidth (actionFont(), actionLabel)) + lsActionGap;

                    if (chevron == nullptr)
                    {
                        chevron = IconSet::find ("chevron-right");

                        chevronInk = IconSet::currentColourStandIn();
                        retintChevron();
                    }
                }

                setMouseCursor (live() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
                setWantsKeyboardFocus (live());
                repaint();
                changed();
            }

            void activate()
            {
                if (runtime == nullptr)
                    return;

                // trigger() may delete the Panel and this row: copies on the stack, no member read after it.
                auto* rt = runtime;
                const auto label = runs[0]->text;
                const auto act = action;
                rt->trigger (label, juce::String(), act);
            }

            LsPlace place;
            lang::Runtime* runtime = nullptr;
            juce::String actionLabel;
            juce::var action;
            std::unique_ptr<juce::Drawable> chevron;
            juce::Colour chevronInk;   // what the chevron is tinted with now; the look's text colour, kept current
            bool clickable = false, hovered = false, streaming = false;
        };

        //======================================================================
        class LsListBlock final : public LsColumn
        {
        public:
            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                imageVariant = lsText (p.props["variant"]) == "image";
                small = cardListSize (ctx, lsText (p.props["size"])) == "small";
                rowChanged();
            }

        private:
            int rowGap() const override  { return small ? 12 : 18; }

            LsPlace placeOf (int index, bool last, bool anySubtitle) const override
            {
                return { index, last, imageVariant, small, anySubtitle };
            }

            bool imageVariant = false, small = false;
        };

        //======================================================================
        constexpr int lsBadge = 24, lsStepGap = 12, lsStepMargin = 18;

        class LsStepsItem final : public TextBlock, public LsRow, public RowMarker
        {
        public:
            LsStepsItem()  : TextBlock ({ textBodyDefaultHeavy, textBodyDefault }, 0, 0)
            {
                contentLeft = lsBadge + lsStepGap;
                runs[1]->useMarkdown (markdown::MdProfile::commonMark);   // a step's details are full markdown; its title stays plain (Task 2.4)
            }

            bool rowHasSubtitle() const override  { return false; }

            juce::String markerText() const override  { return juce::String (place.index + 1); }

            juce::Rectangle<int> markerBounds() const override  { return { 0, 0, lsBadge, lsBadge }; }

            void setPlace (const LsPlace& next) override
            {
                if (next == place)
                    return;

                place = next;
                repaint();
                changed();
            }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                linkTargets (ctx);
                runs[0]->setText (lsText (p.props["title"]));
                runs[1]->setText (lsText (p.props["details"]));
                runs[0]->present = runs[0]->text.isNotEmpty();
                runs[1]->present = runs[1]->text.isNotEmpty();
                lsFade (runs[0]->label, true);
                changed();

                if (auto* host = dynamic_cast<LsRowHost*> (getParentComponent()))
                    host->rowChanged();
            }

            void paint (juce::Graphics& g) override
            {
                const auto badge = juce::Rectangle<float> (0.0f, 0.0f, (float) lsBadge, (float) lsBadge);
                g.setColour (theme::themeOf (*this).field);
                g.fillEllipse (badge.reduced (0.5f));
                g.setColour (theme::themeOf (*this).border);
                g.drawEllipse (badge.reduced (0.5f), 1.0f);
                g.setColour (runs[1]->label.findColour (juce::Label::textColourId));
                g.setFont (textFontFor ({ 12.0f, false, 1.0f }));
                g.drawText (markerText(), badge, juce::Justification::centred, false);

                if (! place.last)
                {
                    g.setColour (theme::themeOf (*this).hairline);
                    g.fillRect (lsBadge / 2, lsBadge, 1, std::max (0, getHeight() - lsBadge));
                }
            }

            int getPreferredHeight (int width) override
            {
                return std::max (lsBadge, TextBlock::getPreferredHeight (width)) + (place.last ? 0 : lsStepMargin);
            }

        private:
            LsPlace place;
        };

        class LsSteps final : public LsColumn
        {
        public:
            void update (const ComponentProps&, const RenderContext&) override  { rowChanged(); }

        private:
            int rowGap() const override  { return 0; }

            LsPlace placeOf (int index, bool last, bool) const override  { return { index, last, false, false, false }; }
        };

        //======================================================================
        constexpr int lsEntityPad = 12;
        constexpr TextStyle lsEntityLeft[]  = { textBodyDefault, textBodySm };            // [small]
        constexpr TextStyle lsEntityRight[] = { textBodyDefaultHeavy, textBodySmHeavy };
        constexpr TextStyle lsEntityFooterRight { 18.0f, true, 1.5f };

        /** One row of cells; `role` says whether it is the header, a body row or the footer. */
        struct LsEntityRow
        {
            enum class Role { header, body, footer };

            LsEntityRow()  : left (textBodyDefault), right (textBodyDefault)
            {
                right.label.setJustificationType (juce::Justification::topRight);
                left.useMarkdown (markdown::MdProfile::inlineOnly);    // both cells are inline markdown (Task 2.4)
                right.useMarkdown (markdown::MdProfile::inlineOnly);
                right.md->setRightAligned (true);
            }

            void set (const juce::var& row, Role newRole, bool small, const RenderContext& ctx)
            {
                left.setLinkTarget (ctx);
                right.setLinkTarget (ctx);
                const auto* o = row.getDynamicObject();
                const auto index = small ? 1u : 0u;
                left.setStyle (lsEntityLeft[index]);
                right.setStyle (newRole == Role::footer ? lsEntityFooterRight : newRole == Role::header ? lsEntityLeft[index] : lsEntityRight[index]);
                left.setText (o != nullptr ? lsText (o->getProperty ("left")) : juce::String());
                right.setText (o != nullptr ? lsText (o->getProperty ("right")) : juce::String());
                lsFade (left.label, newRole == Role::header);
                lsFade (right.label, newRole == Role::header);
            }

            int height (int width)
            {
                const auto half = std::max (1, width / 2);
                return 2 * lsEntityPad + std::max (left.heightAt (half), right.heightAt (half));
            }

            TextRun left, right;
        };

        class LsEntityList final : public RenderedComponent
        {
        public:
            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                const bool small = cardListSize (ctx, lsText (p.props["size"])) == "small";   // small drops header and footer
                std::vector<std::pair<juce::var, LsEntityRow::Role>> wanted;

                if (! small && p.props["header"].getDynamicObject() != nullptr)
                    wanted.emplace_back (p.props["header"], LsEntityRow::Role::header);

                if (const auto* list = p.props["rows"].getArray())
                    for (const auto& item : *list)
                        if (item.getDynamicObject() != nullptr)
                            wanted.emplace_back (item, LsEntityRow::Role::body);

                if (! small && p.props["footer"].getDynamicObject() != nullptr)
                    wanted.emplace_back (p.props["footer"], LsEntityRow::Role::footer);

                while (rows.size() > wanted.size())
                    rows.pop_back();

                while (rows.size() < wanted.size())
                {
                    rows.push_back (std::make_unique<LsEntityRow>());
                    addAndMakeVisible (rows.back()->left.label);
                    addAndMakeVisible (rows.back()->right.label);
                }

                for (size_t i = 0; i < rows.size(); ++i)
                    rows[i]->set (wanted[i].first, wanted[i].second, small, ctx);

                resized();
                invalidatePreferredSize();
                repaint();
            }

            void paint (juce::Graphics& g) override
            {
                g.setColour (theme::themeOf (*this).hairline);

                for (const auto y : dividers)
                    g.fillRect (0, y, getWidth(), 1);
            }

            void resized() override
            {
                dividers.clear();
                const auto width = getWidth(), half = std::max (1, width / 2);
                int y = 0;

                for (size_t i = 0; i < rows.size(); ++i)
                {
                    auto& row = *rows[i];
                    const auto height = row.height (width);

                    for (auto* run : { &row.left, &row.right })
                    {
                        const auto pad = run->padding();
                        run->label.setBorderSize ({ pad / 2, 0, pad - pad / 2, 0 });
                    }

                    row.left.label.setBounds (0, y + lsEntityPad, half, row.left.heightAt (half));
                    row.right.label.setBounds (width - half, y + lsEntityPad, half, row.right.heightAt (half));
                    y += height;

                    if (i + 1 < rows.size())
                        dividers.push_back (y++);   // the 1 px border-bottom of every row but the last
                }
            }

            int getPreferredHeight (int width) override
            {
                int total = 0;

                for (size_t i = 0; i < rows.size(); ++i)
                    total += rows[i]->height (width) + (i + 1 < rows.size() ? 1 : 0);

                return total;
            }

            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        private:
            std::vector<std::unique_ptr<LsEntityRow>> rows;
            std::vector<int> dividers;
        };
    }

    void registerListComponents (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("ListBlock", { "items" }, [] { return std::make_unique<LsListBlock>(); }));
        registry.add (standardComponent ("ListItem", {}, [] { return std::make_unique<LsListItem>(); }));
        registry.add (standardComponent ("EntityList", {}, [] { return std::make_unique<LsEntityList>(); }));
        registry.add (standardComponent ("Steps", { "items" }, [] { return std::make_unique<LsSteps>(); }));
        registry.add (standardComponent ("StepsItem", {}, [] { return std::make_unique<LsStepsItem>(); }));
    }
}
