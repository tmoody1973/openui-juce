#pragma once

#include "../../render/ComponentRegistry.h"
#include "../../render/RenderedComponent.h"
#include "../RestingShadow.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>
#include <vector>

// The layout shared by the five card blocks (Task 3.5; research sections 24 and 25). Snippet and Overview use it now; Context,
// Composite and Visual come with their own tasks and take the same CardBlockConfig.

namespace openui::render::cards
{
    /** research 24 `getRowConfiguration`: how many cards sit in each row. n <= 0 gives none; n = 1 gives [1]; maxPerRow 2 gives pairs
        and a lone last card when n is odd; maxPerRow 3 gives rows of 3, with one row of 2 inserted in the middle when n % 3 == 2 and
        a closing [2, 2] when n % 3 == 1 (no orphan). Ruling 9 records the n = 1 and n = 2 cases. */
    std::vector<int> rowConfiguration (int count, int maxPerRow);

    /** research 25 `withItemContext`. Undefined (void) context keys are dropped first. A null action gives
        `{type: "continue_conversation", params: context}`. An action plan comes back as a copy whose ToAssistant steps have
        "Selected item: " + JSON appended to their context (joined by a newline to an existing string, an object context is
        stringified first); an empty context leaves it as it was. Any other object is the legacy shape `{type?, params?, url?,
        context?}` and gives `{type, params}` with the item context merged last (it wins a clash). */
    juce::var withItemContext (const juce::var& action, const juce::var& context);

    // Small readers shared by the Snippet, Overview, Context, Composite and Visual items.
    /** A string prop of a component value, else void (the reference reads only strings: `getStringProp`). */
    inline juce::var cardStringProp (const juce::var& component, const char* name)
    {
        if (const auto* c = lang::asComponent (component))
            if (const auto v = c->getProperty (name); v.isString())
                return v;

        return {};
    }

    inline juce::var cardRawProp (const juce::var& component, const char* name)
    {
        if (const auto* c = lang::asComponent (component))
            return c->getProperty (name);

        return {};
    }

    inline juce::var cardFirstString (const juce::var& a, const juce::var& b)  { return a.isString() ? a : b; }

    inline RenderedComponent* cardFirstLive (const std::vector<juce::Component::SafePointer<juce::Component>>& list)
    {
        for (const auto& m : list)
            if (m != nullptr)
                if (auto* r = dynamic_cast<RenderedComponent*> (m.getComponent()))
                    return r;

        return nullptr;
    }

    inline void cardSetIfSet (juce::DynamicObject& o, const char* name, const juce::var& v)
    {
        if (! v.isVoid())
            o.setProperty (name, v);
    }

    /** Registers the four card block components (called by registerDateMetricsCards). */
    void registerCardBlocks (ComponentRegistry&);
    void registerContextCompositeVisual (ComponentRegistry&);   // ContextCardItem/Block, CompositeCardItem/Block, VisualCardItem/Block

    /** What distinguishes one block from another. */
    struct CardBlockConfig
    {
        int maxPerRow;
        int carouselWidePx, carouselNarrowPx;   // the carousel item width, and below 30 rem (480 px) when responsive
        bool carouselAllowed;                   // Snippet's schema allows `grid` only
        const char* label;                      // an item's action label when it has no title or id: "<label> <i+1>"
    };

    constexpr int cardBlockNarrowPx = 480, cardBlockMediumPx = 768, cardBlockDefaultGap = 12, cardBlockFadePx = 48;

    /** What a test reads of a block without painting. Bounds are in the block's own coordinates; in carousel mode, in the scrolling
        strip's (so `scrollX()` is how far they have moved left). */
    struct CardBlockView
    {
        virtual ~CardBlockView() = default;

        virtual bool carouselMode() const = 0;
        virtual std::vector<int> rowsNow() const = 0;                         // cards per row as laid out now (carousel: one row of all)
        virtual std::vector<juce::Rectangle<int>> itemBounds() const = 0;     // in item order
        virtual int gapPixels() const = 0;
        virtual int scrollX() const = 0;
        virtual void setScrollX (int) = 0;
        virtual int stripWidth() const = 0;
        virtual void scrollItemIntoView (int index) = 0;   // what tabbing to a card out of sight does

        /** What the block does when keyboard focus moves to `focused` (null: it left): a card, or a part of one, that was reached by
            the Tab key is scrolled into view. A mouse click or a programmatic grab never scrolls (a click on a half-visible card must
            not move it out from under the pointer). */
        virtual void focusMovedTo (juce::Component* focused, juce::Component::FocusChangeType cause) = 0;
        virtual bool fadeLeft() const = 0;
        virtual bool fadeRight() const = 0;
    };

    /** What a test reads of an item and drives without a mouse. */
    struct CardItemView
    {
        virtual ~CardItemView() = default;

        virtual bool clickable() const = 0;        // an action is set and no reply is streaming
        virtual bool chevronShown() const = 0;
        virtual juce::String actionLabel() const = 0;
        virtual juce::var itemContext() const = 0; // what the click adds to the action (itemIndex first)
        virtual bool activate() = 0;               // what a click, Enter or Space runs; false when not clickable
        virtual float coverScale() const  { return 1.0f; }   // the cover image's zoom now: Visual cards grow it to 1.04 on hover
    };

    /** The block's action, as it tells every item (the action is the block's, set once: research 25). */
    struct CardBlockClick
    {
        juce::var action;
        int index = 0;
        juce::String fallbackLabel;   // "Snippet card 3", used when the item has neither a title nor an id
    };

    /** A card: paints its own fill, border and chevron, and runs the block's action with its own context. The block tells it the
        action and its index (`setBlockClick`); the reconciler gives it everything else. */
    class CardItemBase : public RenderedComponent, public CardItemView
    {
    public:
        CardItemBase();

        void setBlockClick (const CardBlockClick&);

        bool clickable() const override;
        bool chevronShown() const override  { return clickable(); }
        juce::String actionLabel() const override;
        juce::var itemContext() const override;
        bool activate() override;

        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void focusGained (FocusChangeType) override;
        void focusLost (FocusChangeType) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        bool keyPressed (const juce::KeyPress&) override;

        /** The resting shadow this card casts when clickable and not hovered; none for a card that has no `box-shadow` in the reference. */
        virtual std::optional<ShadowSize> restingShadow() const  { return std::nullopt; }
        bool shadowShown() const  { return clickable() && ! hovered && restingShadow().has_value(); }

    protected:
        /** The part of update() every card does: the run-time context. A derived update() calls it first. */
        void takeContext (const RenderContext&);

        /** After props that change what a click carries or what the card shows. */
        void interactionChanged();

        /** The card's own context pairs after `itemIndex` and `itemId` (the base writes those two). A void value is dropped later. */
        virtual void addContext (juce::DynamicObject&) const = 0;

        /** Set by the derived update(): the item's `id` and its label's first choice, each a string var or void (the reference reads
            only strings, `getStringProp`). */
        juce::var idVar, titleVar;

        /** The border and padding a card keeps free at every edge (1 px border, 10 px padding), and the chevron's side. */
        static constexpr int chromeInset = 11, chevronSide = 14;

    protected:
        /** Mounts one slot's children into `into` (a SafePointer list the derived class keeps per slot) and lets their clicks fall
            through to the card, except a juce::Button's, which keeps its own. */
        void mountSlot (std::vector<juce::Component::SafePointer<juce::Component>>& into, const std::vector<juce::Component*>& children);

        /** Where the chevron sits, in the card's own coordinates (only asked when clickable). */
        virtual juce::Rectangle<int> chevronBox() const = 0;

        /** The card's fill and border (below its children). The default is the Snippet and Overview look. */
        virtual void paintBackground (juce::Graphics&, const theme::Tokens&);

        /** The chevron's ink; the default is the theme's secondary ink. */
        virtual juce::Colour chevronColour() const;

        bool isHovered() const  { return hovered; }

        /** `.openui-*-card--clickable:hover { transform: scale(0.995) }`. */
        static constexpr float cardHoverScale = 0.995f;

    private:
        void hoverChanged();

        CardBlockClick click;
        lang::Runtime* runtime = nullptr;
        juce::String formName;
        bool streaming = false, hovered = false, focused = false;
        std::unique_ptr<juce::Drawable> chevron;
        juce::Colour chevronInk;
    };

    /** The block: a grid of rows or a scrolling strip of fixed-width cards. */
    class CardBlockLayout : public RenderedComponent, public CardBlockView
    {
    public:
        explicit CardBlockLayout (const CardBlockConfig&);
        ~CardBlockLayout() override;

        void update (const ComponentProps&, const RenderContext&) override;
        void setSlotChildren (const juce::String& slot, const std::vector<juce::Component*>& children) override;
        void resized() override;
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void focusOfChildComponentChanged (FocusChangeType) override;
        int getPreferredHeight (int width) override;
        int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        bool carouselMode() const override  { return carousel; }
        std::vector<int> rowsNow() const override;
        std::vector<juce::Rectangle<int>> itemBounds() const override;
        int gapPixels() const override  { return gap; }
        int scrollX() const override;
        void setScrollX (int) override;
        int stripWidth() const override;
        void scrollItemIntoView (int index) override;
        void focusMovedTo (juce::Component*, FocusChangeType) override;
        bool fadeLeft() const override;
        bool fadeRight() const override;

    private:
        struct Plan;
        struct Scroller;
        struct Strip;

        Plan plan (int width) const;
        std::vector<RenderedComponent*> liveItems() const;
        void tellItems();

        CardBlockConfig config;
        std::vector<juce::Component::SafePointer<juce::Component>> mounted;
        juce::var action;
        bool carousel = false, responsive = true;
        int gap = cardBlockDefaultGap;
        std::unique_ptr<Strip> strip;
        std::unique_ptr<Scroller> scroller;
    };
}
