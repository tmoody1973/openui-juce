#include "CardBlockLayout.h"
#include "../IconSet.h"
#include "../Shared.h"

#include <cmath>

// CardBlockLayout (Task 3.5; research sections 24 and 25): the grid or strip that lays out a card block's items, the row
// configuration, the item context a click adds to the block's action, and the clickable card the items derive from.
//
// Grid: rows from rowConfiguration; under 768 px of the block's OWN width two columns (an odd last card spans both), under 480 px one
// column (`responsive: false` keeps the configuration). Every card in a row is as tall as the tallest, and the gap applies to both axes.
// Carousel (Overview only): fixed-width cards in a row inside a Viewport, 4 px above and below, 48 px edge fades where more is hidden.
// ponytail: the fade is a gradient from the panel ground painted over the strip (JUCE has no mask-image); a card that is not
// on the plain ground shows the edge.
// Hover: a clickable card scales to 0.995 about its centre (`:hover { transform: scale(0.995) }`, setTransform, so layout and hit-testing of
// the neighbours are untouched) and its resting shadow goes. The shadow is drawn by the block, under the cards, so it can fall outside a
// card's own bounds; it is clipped by the block's own edge (a row's bottom shadow shows only in the gap, and the last row's not at all).

namespace openui::render::cards
{
    //==========================================================================
    std::vector<int> rowConfiguration (int count, int maxPerRow)
    {
        if (count <= 0)
            return {};

        if (count == 1)   // the n % 3 == 1 formula below would count -1 rows of 3 (Ruling 9)
            return { 1 };

        std::vector<int> rows;

        if (maxPerRow <= 2)
        {
            for (int left = count; left > 0; left -= 2)
                rows.push_back (left >= 2 ? 2 : 1);

            return rows;
        }

        switch (count % 3)
        {
            case 0:
                rows.assign ((size_t) (count / 3), 3);
                break;

            case 2:   // rows of 3 with one pair spliced in at the middle; n = 2 is just that pair (Ruling 9)
                rows.assign ((size_t) (count / 3), 3);
                rows.insert (rows.begin() + (std::ptrdiff_t) ((rows.size() + 1) / 2), 2);
                break;

            default:  // n % 3 == 1, n >= 4: no row of one; the last two rows are pairs
                rows.assign ((size_t) ((count - 4) / 3), 3);
                rows.push_back (2);
                rows.push_back (2);
                break;
        }

        return rows;
    }

    //==========================================================================
    namespace
    {
        /** JavaScript's JSON.stringify for a var: no spaces after separators. */
        juce::String cblCompactJson (const juce::var& v)
        {
            return juce::JSON::toString (v, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none));
        }

        /** The context without its undefined keys; `count` says how many were kept. */
        juce::var cblWithoutVoid (const juce::var& context, int& count)
        {
            auto* kept = new juce::DynamicObject();
            count = 0;

            if (auto* object = context.getDynamicObject())
                for (const auto& p : object->getProperties())
                    if (! p.value.isVoid())
                    {
                        kept->setProperty (p.name, p.value);
                        ++count;
                    }

            return juce::var (kept);
        }

        bool cblTruthy (const juce::var& v)
        {
            if (v.isVoid() || v.isUndefined())  return false;
            if (v.isString())                   return v.toString().isNotEmpty();
            if (v.isBool())                     return (bool) v;
            if (v.isInt() || v.isInt64())       return (juce::int64) v != 0;
            if (v.isDouble())                   return ! juce::exactlyEqual ((double) v, 0.0) && ! std::isnan ((double) v);
            return true;
        }

        const juce::String cblContinue = "continue_conversation";
    }

    juce::var withItemContext (const juce::var& action, const juce::var& context)
    {
        int count = 0;
        const auto item = cblWithoutVoid (context, count);

        if (const auto* plan = lang::asAction (action))
        {
            if (count == 0)
                return action;

            const auto suffix = "Selected item: " + cblCompactJson (item);
            auto* copy = new lang::ActionValue();
            copy->steps = plan->steps;

            for (auto& step : copy->steps)
            {
                if (step.action != "ToAssistant")
                    continue;

                while (step.args.size() < 2)
                    step.args.add (juce::var());

                const auto existing = step.args[1];
                juce::String next = suffix;

                if (existing.isString())
                    next = existing.toString() + "\n" + suffix;
                else if (! existing.isVoid() && ! existing.isUndefined())
                    next = cblCompactJson (existing) + "\n" + suffix;

                step.args.set (1, next);
            }

            return juce::var (copy);
        }

        auto* result = new juce::DynamicObject();
        const auto* legacy = action.getDynamicObject();

        if (legacy == nullptr)   // no action: continue the conversation with the item as the parameters
        {
            result->setProperty ("type", cblContinue);
            result->setProperty ("params", item);
            return juce::var (result);
        }

        auto* params = new juce::DynamicObject();

        if (auto* old = legacy->getProperty ("params").getDynamicObject())
            for (const auto& p : old->getProperties())
                params->setProperty (p.name, p.value);

        if (const auto url = legacy->getProperty ("url"); ! url.isVoid())
            params->setProperty ("url", url);

        if (const auto text = legacy->getProperty ("context"); cblTruthy (text))
            params->setProperty ("context", text);

        if (auto* itemObject = item.getDynamicObject())
            for (const auto& p : itemObject->getProperties())
                params->setProperty (p.name, p.value);

        const auto type = legacy->getProperty ("type");
        result->setProperty ("type", type.isVoid() ? juce::var (cblContinue) : type);
        result->setProperty ("params", juce::var (params));
        return juce::var (result);
    }

    //==========================================================================
    CardItemBase::CardItemBase()
    {
        setWantsKeyboardFocus (false);
    }

    bool CardItemBase::clickable() const
    {
        return lang::asAction (click.action) != nullptr && ! streaming;
    }

    void CardItemBase::setBlockClick (const CardBlockClick& next)
    {
        // juce::var == on two ActionValues is true whatever they hold, so only the void-to-action and action-to-void transitions register here;
        // a swap between two different actions leaves `clickable()` as it was, which is all interactionChanged() cares about.
        const bool actionChanged = ! (next.action == click.action);
        click = next;

        if (actionChanged)
            interactionChanged();
    }

    void CardItemBase::takeContext (const RenderContext& ctx)
    {
        const bool changed = streaming != ctx.streaming;
        runtime = ctx.runtime;
        formName = ctx.formName;
        streaming = ctx.streaming;

        if (changed)
            interactionChanged();
    }

    void CardItemBase::interactionChanged()
    {
        setWantsKeyboardFocus (clickable());
        setMouseCursor (clickable() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);

        if (! clickable())
            setTransform ({});

        resized();
        repaint();
    }

    juce::String CardItemBase::actionLabel() const
    {
        if (titleVar.isString())  return titleVar.toString();
        if (idVar.isString())     return idVar.toString();
        return click.fallbackLabel;
    }

    juce::var CardItemBase::itemContext() const
    {
        auto* object = new juce::DynamicObject();
        object->setProperty ("itemIndex", click.index);
        object->setProperty ("itemId", idVar);
        addContext (*object);
        return juce::var (object);
    }

    bool CardItemBase::activate()
    {
        if (! clickable() || runtime == nullptr)
            return false;

        // trigger() may delete the Panel and this card: copies on the stack, no member read after it (as Button does).
        auto* rt = runtime;
        const auto label = actionLabel();
        const auto form = formName;
        const auto act = withItemContext (click.action, itemContext());
        rt->trigger (label, form, act);
        return true;
    }

    void CardItemBase::mountSlot (std::vector<juce::Component::SafePointer<juce::Component>>& into,
                                  const std::vector<juce::Component*>& children)
    {
        remountSlot (*this, into, children);

        for (auto* child : children)
            if (child != nullptr && dynamic_cast<juce::Button*> (child) == nullptr)
                child->setInterceptsMouseClicks (false, true);   // a click on the text is the card's; a Button inside keeps its own
    }

    void CardItemBase::paintBackground (juce::Graphics& g, const theme::Tokens& t)
    {
        const bool live = clickable();
        auto box = getLocalBounds().toFloat().reduced (0.5f);

        g.setColour (live ? t.panel : t.ground);
        g.fillRoundedRectangle (box, t.radiusLarge);
        g.setColour (live && hovered ? theme::secondaryInkOf (*this) : t.border);
        g.drawRoundedRectangle (box, t.radiusLarge, 1.0f);
    }

    juce::Colour CardItemBase::chevronColour() const  { return theme::secondaryInkOf (*this); }

    void CardItemBase::paint (juce::Graphics& g)
    {
        paintBackground (g, theme::themeOf (*this));

        if (! chevronShown())
            return;

        if (chevron == nullptr)
        {
            chevron = IconSet::find ("chevron-right");
            chevronInk = IconSet::currentColourStandIn();
        }

        if (chevron != nullptr)
        {
            const auto ink = chevronColour();

            if (ink != chevronInk)
            {
                chevron->replaceColour (chevronInk, ink);
                chevronInk = ink;
            }

            chevron->drawWithin (g, chevronBox().toFloat(), juce::RectanglePlacement::centred, 1.0f);
        }
    }

    void CardItemBase::paintOverChildren (juce::Graphics& g)
    {
        if (! focused || ! clickable())
            return;

        const auto& t = theme::themeOf (*this);
        g.setColour (t.focus);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (t.focusWidth * 0.5f), t.radiusLarge, t.focusWidth);
    }

    void CardItemBase::focusGained (FocusChangeType)
    {
        focused = true;
        repaint();
    }

    void CardItemBase::focusLost (FocusChangeType)
    {
        focused = false;
        repaint();
    }

    void CardItemBase::hoverChanged()
    {
        // ponytail: the pivot is the centre at the moment of entering; a card resized while hovered keeps scaling about the old centre until it is left
        setTransform (hovered && clickable() ? juce::AffineTransform::scale (cardHoverScale, cardHoverScale, (float) getWidth() * 0.5f, (float) getHeight() * 0.5f)
                                             : juce::AffineTransform());
        repaint();

        if (auto* parent = getParentComponent())   // the resting shadow is the parent's
            parent->repaint (getBounds().expanded (restingShadowReach));
    }

    void CardItemBase::mouseEnter (const juce::MouseEvent&)
    {
        hovered = true;
        hoverChanged();
    }

    void CardItemBase::mouseExit (const juce::MouseEvent&)
    {
        hovered = false;
        hoverChanged();
    }

    void CardItemBase::mouseUp (const juce::MouseEvent& e)
    {
        if (! clickable())
            return;

        for (auto* c = e.originalComponent; c != nullptr && c != this; c = c->getParentComponent())
            if (dynamic_cast<juce::Button*> (c) != nullptr)
                return;   // a mouse-up that belongs to a Button inside the card runs that Button's own action only

        if (! e.mouseWasDraggedSinceMouseDown() && getLocalBounds().contains (e.getEventRelativeTo (this).getPosition()))
            activate();
    }

    bool CardItemBase::keyPressed (const juce::KeyPress& key)
    {
        if (clickable() && (key == juce::KeyPress::returnKey || key == juce::KeyPress::spaceKey))
        {
            activate();
            return true;
        }

        return false;
    }

    //==========================================================================
    struct CardBlockLayout::Plan
    {
        std::vector<int> rows;
        std::vector<juce::Rectangle<int>> rects;
        int height = 0, stripWidth = 0;
    };

    struct CardBlockLayout::Scroller final : juce::Viewport
    {
        std::function<void()> onScroll;

        void visibleAreaChanged (const juce::Rectangle<int>&) override
        {
            if (onScroll)
                onScroll();
        }
    };

    /** The carousel's strip: its cards sit on it, so their shadows are painted here. */
    struct CardBlockLayout::Strip final : juce::Component
    {
        std::function<void (juce::Graphics&)> onPaint;

        void paint (juce::Graphics& g) override
        {
            if (onPaint)
                onPaint (g);
        }
    };

    namespace
    {
        void cblPaintShadows (juce::Graphics& g, const std::vector<RenderedComponent*>& items, const theme::Tokens& t)
        {
            for (auto* item : items)
                if (auto* card = dynamic_cast<CardItemBase*> (item); card != nullptr && card->shadowShown())
                    paintRestingShadow (g, card->getBounds().toFloat(), t.radiusLarge, *card->restingShadow(), t);
        }

        /** `gap`: a number is pixels; a string is a number with px, rem or em (16 px). Anything else is the default. */
        int cblParseGap (const juce::var& v)
        {
            if (v.isInt() || v.isInt64() || v.isDouble())
                return std::max (0, juce::roundToInt ((double) v));

            if (! v.isString())
                return cardBlockDefaultGap;

            const auto text = v.toString().trim();
            const auto digits = text.initialSectionContainingOnly ("0123456789.-");
            const auto unit = text.substring (digits.length()).trim();

            if (digits.isEmpty() || (unit != "" && unit != "px" && unit != "rem" && unit != "em"))
                return cardBlockDefaultGap;

            const auto scale = (unit == "rem" || unit == "em") ? 16.0 : 1.0;
            return std::max (0, juce::roundToInt (digits.getDoubleValue() * scale));
        }
    }

    CardBlockLayout::CardBlockLayout (const CardBlockConfig& c)
        : config (c), strip (std::make_unique<Strip>()), scroller (std::make_unique<Scroller>())
    {
        strip->onPaint = [this] (juce::Graphics& g) { cblPaintShadows (g, liveItems(), theme::themeOf (*this)); };
        scroller->setViewedComponent (strip.get(), false);
        scroller->setScrollBarsShown (false, false, false, true);   // no bars, but the wheel and trackpad still scroll sideways
        scroller->setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::all);
        scroller->onScroll = [this] { repaint(); };
        addChildComponent (scroller.get());
        setWantsKeyboardFocus (false);
    }

    CardBlockLayout::~CardBlockLayout() = default;

    void CardBlockLayout::update (const ComponentProps& p, const RenderContext&)
    {
        const auto& props = p.props;
        action = props["action"];
        responsive = ! (props["responsive"].isBool() && ! (bool) props["responsive"]);
        gap = cblParseGap (props["gap"]);

        const bool wantCarousel = config.carouselAllowed && props["layout"].toString() == "carousel";

        if (wantCarousel != carousel)
        {
            carousel = wantCarousel;
            auto& parent = carousel ? static_cast<juce::Component&> (*strip) : static_cast<juce::Component&> (*this);

            for (auto& m : mounted)
                if (m != nullptr)
                    parent.addAndMakeVisible (m.getComponent());
        }

        scroller->setVisible (carousel);
        tellItems();
        resized();
        invalidatePreferredSize();
    }

    void CardBlockLayout::setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children)
    {
        remountSlot (carousel ? static_cast<juce::Component&> (*strip) : static_cast<juce::Component&> (*this), mounted, children);
        tellItems();
        resized();
        invalidatePreferredSize();
    }

    std::vector<RenderedComponent*> CardBlockLayout::liveItems() const
    {
        std::vector<RenderedComponent*> items;

        for (const auto& m : mounted)
            if (m != nullptr)
                if (auto* item = dynamic_cast<RenderedComponent*> (m.getComponent()))
                    items.push_back (item);

        return items;
    }

    void CardBlockLayout::tellItems()
    {
        int index = 0;

        for (auto* item : liveItems())
        {
            if (auto* card = dynamic_cast<CardItemBase*> (item))
                card->setBlockClick ({ action, index, juce::String (config.label) + " " + juce::String (index + 1) });

            ++index;
        }
    }

    CardBlockLayout::Plan CardBlockLayout::plan (int width) const
    {
        Plan out;
        const auto items = liveItems();
        const int n = (int) items.size();

        if (n == 0)
            return out;

        if (carousel)
        {
            const int w = responsive && width < cardBlockNarrowPx ? config.carouselNarrowPx : config.carouselWidePx;
            int h = 0;

            for (auto* item : items)
                h = std::max (h, item->getPreferredHeight (w));

            for (int i = 0; i < n; ++i)
                out.rects.emplace_back (i * (w + gap), 4, w, h);

            out.rows = { n };
            out.stripWidth = n * w + (n - 1) * gap;
            out.height = h + 8;
            return out;
        }

        if (responsive && width < cardBlockNarrowPx)         out.rows.assign ((size_t) n, 1);
        else if (responsive && width < cardBlockMediumPx)    out.rows = rowConfiguration (n, 2);
        else                                                 out.rows = rowConfiguration (n, config.maxPerRow);

        int next = 0, y = 0;

        for (int row = 0; row < (int) out.rows.size(); ++row)
        {
            const int cells = out.rows[(size_t) row];
            const int cellWidth = std::max (0, (width - gap * (cells - 1)) / cells);
            int rowHeight = 0;

            for (int c = 0; c < cells; ++c)
            {
                const int w = c == cells - 1 ? width - c * (cellWidth + gap) : cellWidth;
                rowHeight = std::max (rowHeight, items[(size_t) (next + c)]->getPreferredHeight (std::max (0, w)));
            }

            for (int c = 0; c < cells; ++c)
            {
                const int w = c == cells - 1 ? width - c * (cellWidth + gap) : cellWidth;
                out.rects.emplace_back (c * (cellWidth + gap), y, std::max (0, w), rowHeight);
            }

            next += cells;
            y += rowHeight + (row + 1 < (int) out.rows.size() ? gap : 0);
        }

        out.height = y;
        return out;
    }

    void CardBlockLayout::resized()
    {
        const auto laid = plan (getWidth());
        const auto items = liveItems();

        if (carousel)
        {
            scroller->setBounds (getLocalBounds());
            strip->setSize (std::max (1, laid.stripWidth), std::max (1, laid.height));
        }

        for (size_t i = 0; i < items.size() && i < laid.rects.size(); ++i)
            items[i]->setBounds (laid.rects[i]);

        if (carousel)
            setScrollX (scrollX());

        repaint();
    }

    int CardBlockLayout::getPreferredHeight (int width)
    {
        return plan (width).height;
    }

    std::vector<int> CardBlockLayout::rowsNow() const  { return plan (getWidth()).rows; }

    std::vector<juce::Rectangle<int>> CardBlockLayout::itemBounds() const  { return plan (getWidth()).rects; }

    int CardBlockLayout::stripWidth() const  { return plan (getWidth()).stripWidth; }

    int CardBlockLayout::scrollX() const  { return carousel ? scroller->getViewPositionX() : 0; }

    void CardBlockLayout::setScrollX (int x)
    {
        if (! carousel)
            return;

        const int furthest = std::max (0, strip->getWidth() - scroller->getMaximumVisibleWidth());
        scroller->setViewPosition (juce::jlimit (0, furthest, x), 0);
    }

    bool CardBlockLayout::fadeLeft() const  { return carousel && scrollX() > 0; }

    bool CardBlockLayout::fadeRight() const
    {
        return carousel && scrollX() + scroller->getMaximumVisibleWidth() < strip->getWidth();
    }

    void CardBlockLayout::scrollItemIntoView (int index)
    {
        const auto laid = plan (getWidth());

        if (! carousel || index < 0 || index >= (int) laid.rects.size())
            return;

        const auto card = laid.rects[(size_t) index];
        const int shown = scroller->getMaximumVisibleWidth();

        if (card.getX() < scrollX())                       setScrollX (card.getX());
        else if (card.getRight() > scrollX() + shown)      setScrollX (card.getRight() - shown);
    }

    void CardBlockLayout::focusOfChildComponentChanged (FocusChangeType cause)
    {
        focusMovedTo (getCurrentlyFocusedComponent(), cause);
    }

    void CardBlockLayout::focusMovedTo (juce::Component* focus, FocusChangeType cause)
    {
        if (cause != focusChangedByTabKey && cause != focusChangedDirectly)
            return;   // a click must not move the card out from under the pointer; Tab and a direct move (a screen reader) do scroll

        const auto items = liveItems();

        for (auto* c = focus; c != nullptr && c != this; c = c->getParentComponent())
            for (size_t i = 0; i < items.size(); ++i)
                if (items[i] == c)
                {
                    scrollItemIntoView ((int) i);   // a card tabbed to inside the strip must be in view
                    return;
                }
    }

    void CardBlockLayout::paint (juce::Graphics& g)
    {
        if (! carousel)
            cblPaintShadows (g, liveItems(), theme::themeOf (*this));
    }

    void CardBlockLayout::paintOverChildren (juce::Graphics& g)
    {
        if (! carousel)
            return;

        const auto ground = findColour (juce::ResizableWindow::backgroundColourId);
        const float fade = (float) std::min (cardBlockFadePx, getWidth() / 2);

        if (fadeLeft())
        {
            g.setGradientFill (juce::ColourGradient (ground, 0.0f, 0.0f, ground.withAlpha (0.0f), fade, 0.0f, false));
            g.fillRect (0.0f, 0.0f, fade, (float) getHeight());
        }

        if (fadeRight())
        {
            const float right = (float) getWidth();
            g.setGradientFill (juce::ColourGradient (ground, right, 0.0f, ground.withAlpha (0.0f), right - fade, 0.0f, false));
            g.fillRect (right - fade, 0.0f, fade, (float) getHeight());
        }
    }
}
