#include "Standard.h"

// Tabs, TabItem, Accordion and AccordionItem (Milestone 4, task 7). Reference behaviour:
// docs/plans/research/m4-reference-behaviour.md sections 12 and 13 (OpenUI react-ui 0.20.3). The unity build lists
// TextComponents.cpp, Layout.cpp, Buttons.cpp, Table.cpp and EditableTableCells.cpp first, so this file reuses TextRun,
// LayoutStackComponent, buttonOutlineWash, TblPagerButton and etFocus (the guarded focus grab).
//
// HAND-BUILT, NOT juce::TabbedComponent OR juce::ConcertinaPanel: both take the content away from the reconciler.
// TabbedComponent::changeCallback removes the old tab's component from itself and adds the new one
// (juce_TabbedComponent.cpp:297, :306) and deletes content added with deleteComponentWhenNotNeeded (:45, :162);
// ConcertinaPanel::addPanel wraps each component in a PanelHolder it owns and reparents it there
// (juce_ConcertinaPanel.cpp:227-232, :372-377). R10 needs one live component per statement, parented where the
// reconciler put it, so here every TabItem stays a child of its Tabs (the inactive ones hidden) and every
// AccordionItem keeps its content in a body of its own (hidden while closed). Typed text in a background tab or a
// closed item is the same live editor throughout.
//
// TABS: a strip of triggers (18 px apart, 8 px above and below the label, the active label heavy, a 1.5 px underline
// under it, a 1 px line under the strip), 18 px, then the active TabItem's content (2 px above and below, 18 px between
// components). A strip wider than the Tabs scrolls: chevron buttons at both ends move it 120 px, and a click on a trigger
// centres it. Only the active trigger is in the tab order (roving focus): Left and Right move and activate (wrapping),
// Home and End jump; focus follows. A TabItem without a `value` is not shown; no items renders nothing.
// The active tab is local state (no `$variable`): the first tab by default. RULING (the reference wins over the brief):
// WHILE A REPLY STREAMS and before the person has clicked or pressed a key on the strip, the active tab follows the tab
// whose serialised content grew most recently. A TabItem measures its content as the JSON of lang::summarize (the
// reconciler gives it the slot's value: ComponentDef::seesSlotValues); the first measure only records the size, so a
// full program, or every tab in one chunk, leaves the first tab active. Growth after the stream ends (a Query resolving,
// an edit applied whole) never moves it. Which tab is active is held by identity, so a value still streaming in keeps it.
//
// ACCORDION: single open and collapsible (a click on the open item closes it: zero open is allowed); Enter and Space
// toggle too. Each item: trigger padding 18 px above (0 on the first) and below, a heavy label, a chevron on the right
// (down closed, up open), a 1 px line under every item but the last; open content: 18 px between components and 18 px
// below. The first item opens on mount; then, until the person toggles one, the newest item opens each time the count
// grows. Not drawn: the reference's 0.25 s underline slide and 300 ms chevron and content animations.
// ponytail: no animation; add a juce::ComponentAnimator pass if the motion is wanted.

namespace openui::render
{
    namespace
    {
        constexpr int dcGap = 18, dcTabPadY = 8, dcPanelPad = 2, dcScrollStep = 120, dcChevron = 16, dcChevronGap = 8;
        constexpr float dcIndicator = 1.5f;

        juce::String dcText (const juce::var& v)
        {
            return v.isVoid() || v.isUndefined() || lang::isNull (v) ? juce::String() : lang::toJsString (v);
        }

        juce::Colour dcLine (const juce::Component& c)
        {
            return buttonOutlineWash (c.findColour (juce::GroupComponent::outlineColourId), c.findColour (juce::Label::textColourId));
        }

        /** Sizes and places a TextRun's label at `width` from `top`, as TextBlock does (the line box centres the glyphs). */
        int dcPlace (TextRun& run, int x, int top, int width)
        {
            const auto height = run.heightAt (std::max (1, width));
            const auto pad = run.padding();
            run.label.setBorderSize ({ pad / 2, 0, pad - pad / 2, 0 });
            run.label.setBounds (x, top, std::max (1, width), height);
            return height;
        }

        /** A TabItem or AccordionItem as its parent reads it. */
        struct DcItem
        {
            virtual ~DcItem() = default;
            juce::String value, trigger;
            bool hasValue = false;   // false while `value` is null or not yet streamed; "" is a value (section 12.1)

            /** Reads `value` and `trigger`; true when either changed. */
            bool readItem (const ComponentProps& p)
            {
                const auto& raw = p.props["value"];
                const auto v = dcText (raw), t = dcText (p.props["trigger"]);
                const bool has = ! (raw.isVoid() || raw.isUndefined() || lang::isNull (raw));
                const bool changed = v != value || t != trigger || has != hasValue;
                value = v;
                trigger = t;
                hasValue = has;
                return changed;
            }
        };

        /** The Tabs or Accordion around the items. */
        struct DcHost
        {
            virtual ~DcHost() = default;
            virtual void itemChanged (juce::Component& item, bool grew, bool streaming) = 0;   // its own props changed
            virtual void itemClicked (juce::Component&) {}
        };

        void dcTellHost (juce::Component& item, bool grew, bool streaming)
        {
            if (auto* host = dynamic_cast<DcHost*> (item.getParentComponent()))
                host->itemChanged (item, grew, streaming);
        }

        /** A column of content components, 18 px apart (the Stack's layout with the reference's gap). */
        class DcColumn : public LayoutStackComponent
        {
        public:
            DcColumn()  { spec.gap = dcGap; }
            void update (const ComponentProps&, const RenderContext&) override {}
        };

        //======================================================================
        class DcTabItem final : public DcColumn, public DcItem
        {
        public:
            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                const bool labelChanged = readItem (p);
                const auto size = juce::JSON::toString (lang::summarize (p.props["content"]), true).length();
                const bool grew = measured && size > contentSize;
                measured = true;
                contentSize = size;

                if (labelChanged || grew)
                    dcTellHost (*this, grew, ctx.streaming);
            }

        private:
            int contentSize = 0;
            bool measured = false;
        };

        //======================================================================
        /** A Tabs trigger: the label, and the underline while it is the active tab. Arrow keys go to the Tabs. */
        class DcTabTrigger final : public juce::Button
        {
        public:
            explicit DcTabTrigger (std::function<bool (const juce::KeyPress&)> keys)
                : juce::Button ({}), run (textBodyDefault), onKey (std::move (keys))
            {
                addAndMakeVisible (run.label);
                setMouseCursor (juce::MouseCursor::PointingHandCursor);
            }

            void set (const juce::String& text, bool isActive)
            {
                setButtonText (text);   // the title a screen reader announces (RenderedComponent::titleInner)
                run.setText (text);
                active = isActive;
                const auto& style = active ? textBodyDefaultHeavy : textBodyDefault;

                if (! run.hasStyle (style))
                    run.setStyle (style);

                setToggleState (active, juce::dontSendNotification);
                setWantsKeyboardFocus (active);
                repaint();
            }

            int naturalWidth() const  { return run.naturalWidth(); }
            static int height()       { return 2 * dcTabPadY + textLineBox (textBodyDefault); }

            void resized() override  { dcPlace (run, 0, dcTabPadY, getWidth()); }

            void paintButton (juce::Graphics& g, bool, bool) override
            {
                const auto ink = findColour (juce::Label::textColourId);
                g.setColour (ink);

                if (active)
                    g.fillRect (juce::Rectangle<float> (0.0f, (float) getHeight() - dcIndicator, (float) getWidth(), dcIndicator));

                if (hasKeyboardFocus (false))
                    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.75f, 2.0f), 4.0f, 1.5f);
            }

            bool keyPressed (const juce::KeyPress& key) override
            {
                return onKey (key) || juce::Button::keyPressed (key);
            }

        private:
            TextRun run;
            std::function<bool (const juce::KeyPress&)> onKey;
            bool active = false;
        };

        //======================================================================
        class DcTabs final : public RenderedComponent, public DcHost, public DisclosureView
        {
        public:
            DcTabs()
            {
                addAndMakeVisible (rail);
                rail.setInterceptsMouseClicks (false, true);
                addChildComponent (scrollLeft);
                addChildComponent (scrollRight);
                scrollLeft.onClick = [this] { scrollBy (-dcScrollStep); };
                scrollRight.onClick = [this] { scrollBy (dcScrollStep); };
            }

            void update (const ComponentProps&, const RenderContext&) override {}   // its only prop is the `items` slot

            void setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children) override
            {
                for (auto& old : items)
                    if (old != nullptr && std::find (children.begin(), children.end(), old.getComponent()) == children.end())
                        removeChildComponent (old.getComponent());

                items.clear();

                for (auto* child : children)
                {
                    if (child == nullptr)
                        continue;

                    if (child->getParentComponent() != this)
                        addChildComponent (child);   // hidden: settle() shows the active one

                    items.emplace_back (child);
                }

                settle();
            }

            void itemChanged (juce::Component& item, bool grew, bool streaming) override
            {
                const auto list = shown();   // a tab not shown never takes the selection (ledger 169)

                if (grew && streaming && ! userChose && std::find (list.begin(), list.end(), &item) != list.end())
                    active = &item;

                settle();
            }

            //==================================================================
            juce::StringArray triggerLabels() const override
            {
                juce::StringArray out;

                for (auto* item : shown())
                    out.add (dynamic_cast<DcItem*> (item)->trigger);

                return out;
            }

            int openIndex() const override
            {
                const auto list = shown();
                const auto at = std::find (list.begin(), list.end(), active.getComponent());
                return at == list.end() ? -1 : (int) (at - list.begin());
            }

            void clickTrigger (int index) override  { select (index); }

            juce::Button* triggerButton (int index) override
            {
                return juce::isPositiveAndBelow (index, (int) triggers.size()) ? triggers[(size_t) index].get() : nullptr;
            }

            //==================================================================
            void paint (juce::Graphics& g) override
            {
                if (triggers.empty())
                    return;

                g.setColour (dcLine (*this));
                g.fillRect (0, DcTabTrigger::height() - 1, getWidth(), 1);
            }

            void resized() override
            {
                layoutStrip();
                const auto width = getWidth();

                for (auto* item : shown())
                    if (auto* r = dynamic_cast<RenderedComponent*> (item))
                        r->setBounds (0, panelTop(), width, r->getPreferredHeight (width));
            }

            int getPreferredHeight (int width) override
            {
                auto* r = dynamic_cast<RenderedComponent*> (active.getComponent());
                return r == nullptr ? 0 : panelTop() + r->getPreferredHeight (width) + dcPanelPad;
            }

            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        private:
            static int panelTop()  { return DcTabTrigger::height() + dcGap + dcPanelPad; }

            /** The TabItems shown, in slot order: ours, with a value that is not null ("" counts, section 12.1). */
            std::vector<juce::Component*> shown() const
            {
                std::vector<juce::Component*> out;

                for (const auto& i : items)
                    if (i != nullptr && i->getParentComponent() == this)
                        if (auto* tab = dynamic_cast<DcTabItem*> (i.getComponent()); tab != nullptr && tab->hasValue)
                            out.push_back (tab);

                return out;
            }

            /** The person chose a tab (a click, a key): from now on the stream does not move the selection. */
            void select (int index)
            {
                const auto list = shown();

                if (! juce::isPositiveAndBelow (index, (int) list.size()))
                    return;

                auto* before = triggerButton (openIndex());
                const bool hadFocus = before != nullptr && before->hasKeyboardFocus (false);
                userChose = true;
                active = list[(size_t) index];
                settle();
                centre (index);

                // A mouse click does not move the focus (only the active trigger wants it), so the ring would stay on
                // the old trigger: move it with the selection, as the arrow keys do (ledger 169).
                if (auto* b = triggerButton (index); hadFocus && b != nullptr)
                    etFocus (*b);
            }

            bool key (const juce::KeyPress& press)
            {
                const auto n = (int) shown().size(), at = std::max (0, openIndex());
                int next = -1;

                if (n == 0)                                          return false;
                if (press.isKeyCode (juce::KeyPress::leftKey))       next = (at + n - 1) % n;
                else if (press.isKeyCode (juce::KeyPress::rightKey)) next = (at + 1) % n;
                else if (press.isKeyCode (juce::KeyPress::homeKey))  next = 0;
                else if (press.isKeyCode (juce::KeyPress::endKey))   next = n - 1;
                else                                                 return false;

                select (next);

                if (auto* b = triggerButton (next))
                    etFocus (*b);

                return true;
            }

            /** After the items, their labels or the active tab changed: triggers, visibility, layout. */
            void settle()
            {
                const auto list = shown();

                if (std::find (list.begin(), list.end(), active.getComponent()) == list.end())
                    active = list.empty() ? nullptr : list.front();

                while (triggers.size() > list.size())
                    triggers.pop_back();

                while (triggers.size() < list.size())
                {
                    const auto index = (int) triggers.size();
                    triggers.push_back (std::make_unique<DcTabTrigger> ([this] (const juce::KeyPress& k) { return key (k); }));
                    triggers.back()->onClick = [this, index] { select (index); };
                    rail.addAndMakeVisible (*triggers.back());
                }

                for (size_t i = 0; i < list.size(); ++i)
                    triggers[i]->set (dynamic_cast<DcItem*> (list[i])->trigger, list[i] == active.getComponent());

                for (auto* child : getChildren())
                    if (child != &rail && child != &scrollLeft && child != &scrollRight)
                        child->setVisible (child == active.getComponent());

                resized();
                repaint();
                invalidatePreferredSize();
            }

            void layoutStrip()
            {
                const auto height = DcTabTrigger::height();
                int total = 0;

                for (auto& t : triggers)
                    total += (total > 0 ? dcGap : 0) + t->naturalWidth();

                const bool overflow = total > getWidth();
                scrollLeft.setVisible (overflow);
                scrollRight.setVisible (overflow);
                auto strip = juce::Rectangle<int> (0, 0, getWidth(), height);

                if (overflow)
                {
                    scrollLeft.setBounds (strip.removeFromLeft (tblPagerButton).withSizeKeepingCentre (tblPagerButton, tblPagerButton));
                    scrollRight.setBounds (strip.removeFromRight (tblPagerButton).withSizeKeepingCentre (tblPagerButton, tblPagerButton));
                }

                rail.setBounds (strip);
                maxScroll = std::max (0, total - strip.getWidth());
                scrollX = juce::jlimit (0, maxScroll, scrollX);
                scrollLeft.setEnabled (scrollX > 0);
                scrollRight.setEnabled (scrollX < maxScroll);
                int x = -scrollX;

                for (auto& t : triggers)
                {
                    t->setBounds (x, 0, t->naturalWidth(), height);
                    x += t->naturalWidth() + dcGap;
                }
            }

            void scrollBy (int delta)
            {
                scrollX = juce::jlimit (0, maxScroll, scrollX + delta);
                layoutStrip();
            }

            /** The reference's click-centering: an overflowing strip scrolls the chosen trigger to its middle. */
            void centre (int index)
            {
                if (auto* t = triggerButton (index); t != nullptr && maxScroll > 0)
                    scrollBy (t->getBounds().getCentreX() - rail.getWidth() / 2);
            }

            std::vector<juce::Component::SafePointer<juce::Component>> items;
            std::vector<std::unique_ptr<DcTabTrigger>> triggers;
            juce::Component::SafePointer<juce::Component> active;
            juce::Component rail;
            TblPagerButton scrollLeft { "Scroll tabs left", false }, scrollRight { "Scroll tabs right", true };
            int scrollX = 0, maxScroll = 0;
            bool userChose = false;
        };

        //======================================================================
        /** An Accordion trigger: a heavy label and a chevron, padding above (none on the first item) and below. */
        class DcAccordionTrigger final : public juce::Button
        {
        public:
            DcAccordionTrigger()  : juce::Button ({}), run (textBodyDefaultHeavy)
            {
                addAndMakeVisible (run.label);
                setMouseCursor (juce::MouseCursor::PointingHandCursor);
            }

            void set (const juce::String& text, bool isOpen, bool isFirst)
            {
                setButtonText (text);
                run.setText (text);
                open = isOpen;
                first = isFirst;
                setToggleState (open, juce::dontSendNotification);
                repaint();
            }

            int heightAt (int width)  { return top() + run.heightAt (labelWidth (width)) + dcGap; }

            void resized() override  { dcPlace (run, 0, top(), labelWidth (getWidth())); }

            void paintButton (juce::Graphics& g, bool, bool) override
            {
                const auto ink = findColour (juce::Label::textColourId);
                const auto c = juce::Point<float> ((float) getWidth() - dcChevron / 2.0f, (float) top() + (float) textLineBox (textBodyDefaultHeavy) / 2.0f);
                const auto dy = open ? -2.0f : 2.0f;   // the chevron points down closed, up open
                juce::Path chevron;
                chevron.startNewSubPath (c.x - 5.0f, c.y - dy);
                chevron.lineTo (c.x, c.y + dy);
                chevron.lineTo (c.x + 5.0f, c.y - dy);
                g.setColour (ink);
                g.strokePath (chevron, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

                if (hasKeyboardFocus (false))
                    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.75f), 4.0f, 1.5f);
            }

            bool keyPressed (const juce::KeyPress& key) override
            {
                if (key.isKeyCode (juce::KeyPress::spaceKey))
                {
                    triggerClick();
                    return true;
                }

                return juce::Button::keyPressed (key);   // Enter
            }

        private:
            int top() const  { return first ? 0 : dcGap; }
            static int labelWidth (int width)  { return std::max (1, width - dcChevron - dcChevronGap); }

            TextRun run;
            bool open = false, first = true;
        };

        //======================================================================
        class DcAccordionItem final : public RenderedComponent, public DcItem
        {
        public:
            DcAccordionItem()
            {
                addAndMakeVisible (button);
                addChildComponent (body);
                button.onClick = [this]
                {
                    if (auto* host = dynamic_cast<DcHost*> (getParentComponent()))
                        host->itemClicked (*this);
                };
            }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                if (readItem (p))
                {
                    button.set (trigger, open, first);
                    dcTellHost (*this, false, ctx.streaming);
                    changed();
                }
            }

            /** The content lives in `body`, which is hidden while the item is closed (the content keeps its own visibility). */
            void setSlotChildren (const juce::String& slot, const std::vector<juce::Component*>& children) override
            {
                body.setSlotChildren (slot, children);
                changed();
            }

            void setPlace (bool isOpen, bool isFirst, bool isLast)
            {
                if (isOpen == open && isFirst == first && isLast == last)
                    return;

                open = isOpen;
                first = isFirst;
                last = isLast;
                button.set (trigger, open, first);
                body.setVisible (open);
                changed();
            }

            bool isOpen() const              { return open; }
            juce::Button& triggerButton()    { return button; }

            void paint (juce::Graphics& g) override
            {
                if (last)
                    return;

                g.setColour (dcLine (*this));
                g.fillRect (0, getHeight() - 1, getWidth(), 1);
            }

            void resized() override
            {
                const auto width = getWidth(), top = button.heightAt (width);
                button.setBounds (0, 0, width, top);
                body.setBounds (0, top, width, body.getPreferredHeight (width));
            }

            int getPreferredHeight (int width) override
            {
                return button.heightAt (width) + (open ? body.getPreferredHeight (width) + dcGap : 0) + (last ? 0 : 1);
            }

            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        private:
            void changed()
            {
                resized();
                repaint();
                invalidatePreferredSize();
            }

            DcAccordionTrigger button;
            DcColumn body;
            bool open = false, first = true, last = true;
        };

        //======================================================================
        class DcAccordion final : public RenderedComponent, public DcHost, public DisclosureView
        {
        public:
            void update (const ComponentProps&, const RenderContext&) override {}   // its only prop is the `items` slot

            void setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children) override
            {
                for (auto& old : items)
                    if (old != nullptr && std::find (children.begin(), children.end(), old.getComponent()) == children.end())
                        removeChildComponent (old.getComponent());

                items.clear();

                for (auto* child : children)
                {
                    if (child == nullptr)
                        continue;

                    if (child->getParentComponent() != this)
                        addAndMakeVisible (child);

                    items.emplace_back (child);
                }

                // The first item opens on mount; then the newest each time the count grows, until the person toggles one.
                const auto list = shown();
                const auto count = (int) list.size();

                if (! userChose && count > seenCount)
                    open = seenCount == 0 ? list.front() : list.back();

                seenCount = count;
                settle();
            }

            void itemChanged (juce::Component&, bool, bool) override  { settle(); }

            void itemClicked (juce::Component& item) override
            {
                userChose = true;
                open = open.getComponent() == &item ? nullptr : &item;
                settle();
            }

            //==================================================================
            juce::StringArray triggerLabels() const override
            {
                juce::StringArray out;

                for (auto* item : shown())
                    out.add (item->trigger);

                return out;
            }

            int openIndex() const override
            {
                const auto list = shown();

                for (size_t i = 0; i < list.size(); ++i)
                    if (list[i]->isOpen())
                        return (int) i;

                return -1;
            }

            void clickTrigger (int index) override
            {
                const auto list = shown();

                if (juce::isPositiveAndBelow (index, (int) list.size()))
                    itemClicked (*list[(size_t) index]);
            }

            juce::Button* triggerButton (int index) override
            {
                const auto list = shown();
                return juce::isPositiveAndBelow (index, (int) list.size()) ? &list[(size_t) index]->triggerButton() : nullptr;
            }

            //==================================================================
            void resized() override
            {
                int y = 0;

                for (auto* item : shown())
                {
                    const auto height = item->getPreferredHeight (getWidth());
                    item->setBounds (0, y, getWidth(), height);
                    y += height;
                }
            }

            int getPreferredHeight (int width) override
            {
                int total = 0;

                for (auto* item : shown())
                    total += item->getPreferredHeight (width);

                return total;
            }

            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        private:
            std::vector<DcAccordionItem*> shown() const
            {
                std::vector<DcAccordionItem*> out;

                for (const auto& i : items)
                    if (i != nullptr && i->getParentComponent() == this)
                        if (auto* item = dynamic_cast<DcAccordionItem*> (i.getComponent()))
                            out.push_back (item);

                return out;
            }

            void settle()
            {
                const auto list = shown();

                for (size_t i = 0; i < list.size(); ++i)
                    list[i]->setPlace (list[i] == open.getComponent(), i == 0, i + 1 == list.size());

                resized();
                invalidatePreferredSize();
            }

            std::vector<juce::Component::SafePointer<juce::Component>> items;
            juce::Component::SafePointer<juce::Component> open;
            int seenCount = 0;
            bool userChose = false;
        };
    }

    void registerDisclosureComponents (ComponentRegistry& registry)
    {
        auto tabItem = standardComponent ("TabItem", { "content" }, [] { return std::make_unique<DcTabItem>(); });
        tabItem.seesSlotValues = true;   // it measures its content to follow the stream (see TABS above)

        registry.add (standardComponent ("Tabs", { "items" }, [] { return std::make_unique<DcTabs>(); }));
        registry.add (std::move (tabItem));
        registry.add (standardComponent ("Accordion", { "items" }, [] { return std::make_unique<DcAccordion>(); }));
        registry.add (standardComponent ("AccordionItem", { "content" }, [] { return std::make_unique<DcAccordionItem>(); }));
        registerCarouselComponent (registry);
        registerModalComponent (registry);
    }
}
