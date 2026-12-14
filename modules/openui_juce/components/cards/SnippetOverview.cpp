#include "CardBlockLayout.h"

// SnippetCardItem / SnippetCardBlock and OverviewCardItem / OverviewCardBlock (Task 3.5; research sections 18 to 21).
//
// Snippet card: a row, 12 px between the lhs (fills, may shrink) and the rhs (its own width, text size xs by Ruling 10), 11 px of
// border and padding all round, the content centred vertically. When there is no rhs and the card is clickable, a 14 px chevron stands where
// the rhs would. Overview card: a column, the top (at least 24 px, with the chevron on its right when clickable) and the bottom metric 18 px
// below it, pinned to the bottom when the row makes the card taller.

namespace openui::render::cards
{
    namespace
    {
        constexpr int snippetGap = 12, overviewGap = 18, overviewTopMin = 24, overviewChevronGap = 8;

        /** A string prop of a component value, else void (the reference reads only strings: `getStringProp`). */
        juce::var cardStringProp (const juce::var& component, const char* name)
        {
            if (const auto* c = lang::asComponent (component))
                if (const auto v = c->getProperty (name); v.isString())
                    return v;

            return {};
        }

        juce::var cardRawProp (const juce::var& component, const char* name)
        {
            if (const auto* c = lang::asComponent (component))
                return c->getProperty (name);

            return {};
        }

        juce::var cardFirstString (const juce::var& a, const juce::var& b)  { return a.isString() ? a : b; }

        RenderedComponent* cardFirstLive (const std::vector<juce::Component::SafePointer<juce::Component>>& list)
        {
            for (const auto& m : list)
                if (m != nullptr)
                    if (auto* r = dynamic_cast<RenderedComponent*> (m.getComponent()))
                        return r;

            return nullptr;
        }

        void cardSetIfSet (juce::DynamicObject& o, const char* name, const juce::var& v)
        {
            if (! v.isVoid())
                o.setProperty (name, v);
        }
    }

    //==========================================================================
    class SnippetCardItem final : public CardItemBase
    {
    public:
        // snippetCardBlock.css: .openui-value-card--clickable { box-shadow: var(--openui-shadow-s) }, none on hover and when static
        std::optional<ShadowSize> restingShadow() const override  { return ShadowSize::small; }

        void update (const ComponentProps& p, const RenderContext& ctx) override
        {
            takeContext (ctx);
            idVar = p.props["id"].isString() ? p.props["id"] : juce::var();
            titleVar = cardStringProp (p.props["lhs"], "title");
            subtitle = cardStringProp (p.props["lhs"], "subtitle");
            value = cardStringProp (p.props["rhs"], "value");
            hasRhs = lang::asComponent (p.props["rhs"]) != nullptr;
            resized();
            repaint();
            invalidatePreferredSize();
        }

        void adjustSlotContext (const juce::String& slot, RenderContext& ctx) override
        {
            ctx.cardSlot = slot == "rhs" ? CardSlot::snippetRhs : CardSlot::none;
        }

        void setSlotChildren (const juce::String& slot, const std::vector<juce::Component*>& children) override
        {
            mountSlot (slot == "rhs" ? rhsMounted : lhsMounted, children);
            resized();
            invalidatePreferredSize();
        }

        bool chevronShown() const override  { return clickable() && ! hasRhs; }

        int getPreferredHeight (int width) override
        {
            const auto s = split (width);
            int h = 0;

            if (auto* lhs = cardFirstLive (lhsMounted))  h = std::max (h, lhs->getPreferredHeight (s.lhs));
            if (auto* rhs = cardFirstLive (rhsMounted))  h = std::max (h, rhs->getPreferredHeight (s.rhs));

            return h + 2 * chromeInset;
        }

        int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        void resized() override
        {
            const auto inner = getLocalBounds().reduced (chromeInset);
            const auto s = split (getWidth());

            if (auto* lhs = cardFirstLive (lhsMounted))
            {
                const int h = std::min (inner.getHeight(), lhs->getPreferredHeight (s.lhs));
                lhs->setBounds (inner.getX(), inner.getCentreY() - h / 2, s.lhs, h);
            }

            if (auto* rhs = cardFirstLive (rhsMounted))
            {
                const int h = std::min (inner.getHeight(), rhs->getPreferredHeight (s.rhs));
                rhs->setBounds (inner.getRight() - s.rhs, inner.getCentreY() - h / 2, s.rhs, h);
            }
        }

    protected:
        void addContext (juce::DynamicObject& o) const override
        {
            cardSetIfSet (o, "itemTitle", titleVar);
            cardSetIfSet (o, "itemSubtitle", subtitle);
            cardSetIfSet (o, "itemValue", value);
        }

        juce::Rectangle<int> chevronBox() const override
        {
            const auto inner = getLocalBounds().reduced (chromeInset);
            return { inner.getRight() - chevronSide, inner.getCentreY() - chevronSide / 2, chevronSide, chevronSide };
        }

    private:
        struct Split { int lhs, rhs; };

        /** The widths of the two sides at card width `width`. */
        Split split (int width)
        {
            const int inner = std::max (0, width - 2 * chromeInset);

            if (auto* rhs = cardFirstLive (rhsMounted))
            {
                const int r = std::min (rhs->getPreferredWidth (inner), inner / 2);
                return { std::max (0, inner - r - snippetGap), r };
            }

            return { std::max (0, inner - (chevronShown() ? chevronSide + snippetGap : 0)), 0 };
        }

        std::vector<juce::Component::SafePointer<juce::Component>> lhsMounted, rhsMounted;
        juce::var subtitle, value;
        bool hasRhs = false;
    };

    //==========================================================================
    class OverviewCardItem final : public CardItemBase
    {
    public:
        // overviewCardBlock.css: .openui-overview-card--clickable { box-shadow: var(--openui-shadow-m) }, none on hover and when static
        std::optional<ShadowSize> restingShadow() const override  { return ShadowSize::medium; }

        void update (const ComponentProps& p, const RenderContext& ctx) override
        {
            takeContext (ctx);
            idVar = p.props["id"].isString() ? p.props["id"] : juce::var();
            titleVar = cardFirstString (cardStringProp (p.props["top"], "title"), cardStringProp (p.props["top"], "value"));
            subtitle = cardFirstString (cardStringProp (p.props["top"], "subtitle"), cardStringProp (p.props["top"], "subtext"));
            metricValue = cardRawProp (p.props["bottom"], "value");
            resized();
            repaint();
            invalidatePreferredSize();
        }

        void adjustSlotContext (const juce::String&, RenderContext& ctx) override  { ctx.cardSlot = CardSlot::none; }

        void setSlotChildren (const juce::String& slot, const std::vector<juce::Component*>& children) override
        {
            mountSlot (slot == "bottom" ? bottomMounted : topMounted, children);
            resized();
            invalidatePreferredSize();
        }

        int getPreferredHeight (int width) override
        {
            const int inner = std::max (0, width - 2 * chromeInset);
            const int topH = topRowHeight (inner);
            int h = topH;

            if (auto* bottom = cardFirstLive (bottomMounted))
                h += overviewGap + bottom->getPreferredHeight (inner);

            return h + 2 * chromeInset;
        }

        int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        void resized() override
        {
            const auto inner = getLocalBounds().reduced (chromeInset);
            const int topWidth = topAvailable (inner.getWidth());

            if (auto* top = cardFirstLive (topMounted))
                top->setBounds (inner.getX(), inner.getY(), topWidth, top->getPreferredHeight (topWidth));

            if (auto* bottom = cardFirstLive (bottomMounted))
            {
                const int h = bottom->getPreferredHeight (inner.getWidth());
                bottom->setBounds (inner.getX(), inner.getBottom() - h, inner.getWidth(), h);
            }
        }

    protected:
        void addContext (juce::DynamicObject& o) const override
        {
            cardSetIfSet (o, "itemTitle", titleVar);
            cardSetIfSet (o, "itemSubtitle", subtitle);
            cardSetIfSet (o, "itemMetricValue", metricValue);
        }

        juce::Rectangle<int> chevronBox() const override
        {
            const auto inner = getLocalBounds().reduced (chromeInset);
            const int row = topRowHeight (inner.getWidth());
            return { inner.getRight() - chevronSide, inner.getY() + (row - chevronSide) / 2, chevronSide, chevronSide };
        }

    private:
        int topAvailable (int inner) const  { return std::max (0, inner - (clickable() ? chevronSide + overviewChevronGap : 0)); }

        int topRowHeight (int inner) const
        {
            auto* top = cardFirstLive (topMounted);
            return std::max (overviewTopMin, top != nullptr ? top->getPreferredHeight (topAvailable (inner)) : 0);
        }

        std::vector<juce::Component::SafePointer<juce::Component>> topMounted, bottomMounted;
        juce::var subtitle, metricValue;
    };

    //==========================================================================
    void registerCardBlocks (ComponentRegistry& registry)
    {
        auto add = [&registry] (const char* name, juce::StringArray slots, auto make, bool leaveSlotValues)
        {
            auto def = standardComponent (name, std::move (slots), make);
            def.slotValuesForUpdates = leaveSlotValues;   // an item reads its lhs/rhs/top/bottom values for the click context
            registry.add (std::move (def));
        };

        add ("SnippetCardItem", { "lhs", "rhs" }, [] { return std::make_unique<SnippetCardItem>(); }, true);
        add ("OverviewCardItem", { "top", "bottom" }, [] { return std::make_unique<OverviewCardItem>(); }, true);

        // maxPerRow, carousel widths (wide, under 30 rem; 1 rem = 16 px), carousel allowed, the numbered action label.
        add ("SnippetCardBlock", { "items" },
             [] { return std::make_unique<CardBlockLayout> (CardBlockConfig { 2, 280, 240, false, "Snippet card" }); }, false);
        add ("OverviewCardBlock", { "items" },
             [] { return std::make_unique<CardBlockLayout> (CardBlockConfig { 3, 240, 200, true, "Overview card" }); }, false);
    }
}
