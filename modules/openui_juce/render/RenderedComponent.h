#pragma once

#include "FormValidation.h"
#include "PanelServices.h"
#include "../lang/Runtime.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <functional>
#include <map>
#include <vector>

// THE R11 CONTRACT, for a component you register (a third-party or Sixteen audio component, M7). The standard
// components follow the same rules; read this before writing one.
//
//   1. update() must not write state. It runs inside a reconcile pass and any number of times; a write there
//      re-evaluates the program and replaces the tree being walked. Write only from a user gesture (a callback of
//      your own widget), never from update().
//   2. Writes made while `ctx.statementOpen` is true are HELD by the field until its statement closes (m3-rulings.md Rulings 23,
//      24, 24a; see "HELD TEXT" in components/FieldBase.h). Do not write under a half-written name or binding; a
//      component that is not a FieldBase must hold its own writes the same way, or write nothing while open.
//   3. The reconciler sets the accessible title on your component (setAccessibleTitle, which also titles your inner
//      focusable widgets that are not RenderedComponents) and the explicit focus order, on EVERY pass, after update().
//      Do not set either yourself; a value you set will be overwritten. The one exception is an inner juce::Button:
//      titleInner gives it its own button text, else a title it already has, else the component's, so a button that
//      sets its own title keeps it (ImGallery titles its thumbnail tiles with each picture's alt, Images.cpp).
//   4. Reading your bound value: `ComponentProps::props[<prop>]` already holds the bound variable's current value
//      (the reconciler resolved it); `ComponentProps::bindings` names the `$var`. For an unbound form field, read the
//      store through `ctx.runtime->store()` (the FieldBase `incomingValue()` shows the precedence: binding, then the
//      form field's stored value, then the prop). FieldBase is not exported to third parties; M7 decides whether it is.
//   5. Destruction: the reconciler owns you for the statement's lifetime and may destroy you in any pass, or the host
//      may delete the whole Panel from inside an onEvent. No callback, timer or async task of yours may run after you
//      are destroyed: use juce::Component::SafePointer or a weak token, and unregister anything you registered
//      (a FormValidation field, a listener) in your destructor. `ctx.runtime`, `ctx.validation` and `ctx.services`
//      may be kept until then and no longer; copy any other pointer you need. The `PanelServices` struct itself stays
//      valid that long, but either of its members (`overlay`, `images`) may become null at any time: the Panel nulls
//      both when it is deleted, which a host may do while a pass is still running. Read `services->overlay` and
//      `services->images` at each use and check for null ("not available"); never keep a copy of either pointer, or
//      hold the OverlayHost (a juce::Component) by SafePointer, as Modal does.
//
namespace openui::render
{
    /** What a component is told on every update. `props` is the component's props object, each
        bound prop already replaced by the bound variable's current value; `bindings` maps a prop
        name to its `$var` (empty for a prop that is not bound). */
    struct ComponentProps
    {
        juce::var props;
        std::map<juce::String, juce::String> bindings;
    };

    /** Which slot of a card block a component sits under, if any (m5-rulings.md Ruling 10). The card sets it for a slot
        in `adjustSlotContext`; every descendant of that slot inherits it, and the standard components that the reference
        sizes inside a card (Text, BoldText, ListBlock, EntityList, TagBlock, Button) read it to override their own size. `overImage` is the
        Visual card's tag slot and a Context card's title slot when it has a picture: a Tag there is size sm on a dark translucent pill. */
    enum class CardSlot { none, compositeBody, compositeFooter, snippetRhs, overImage };

    /** Where and how the component is being rendered. The pointers are owned by the Panel and
        outlive every call; a component must not keep them past the call except `runtime`,
        `validation` and `services`, which it may use until it is destroyed. */
    struct RenderContext
    {
        lang::Runtime* runtime = nullptr;
        juce::String formName;          // the enclosing Form's name, empty outside a form
        bool streaming = false;         // a reply is still arriving
        FormValidation* validation = nullptr;   // the enclosing Form's group, or null
        bool statementOpen = false;     // this component's own statement is the unfinished tail of the stream (m3-rulings.md Ruling 24)
        juce::String fieldLabel;        // the enclosing FormControl's label, empty outside one (a control's accessible title)
        CardSlot cardSlot = CardSlot::none;   // the card slot this component sits under; none outside a card block
        PanelServices* services = nullptr;   // the Panel's overlay host and image loader (design 6.3a); null outside a Panel;
                                             // either member may become null at any time (R11 rule 5): check before use
    };

    /** Runs `write` once, on the message thread, in the next turn of the message loop: after the reconcile pass that is
        running now (or the update() that asked) has returned, never inside it. Skipped when `owner` has been destroyed by
        then (a pass may delete it, or the host may delete the Panel). The one way a component writes state "after the pass"
        (m5-rulings.md Ruling 11); `write` captures `this` freely, because the owner's death cancels it. Copy what the write
        needs before calling anything that may delete the Panel: nothing of the owner is touched after such a call. */
    inline void afterPass (juce::Component& owner, std::function<void()> write)
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<juce::Component> (&owner), job = std::move (write)]
        {
            if (safe != nullptr)
                job();
        });
    }

    /** The one interface every native control implements (R11). The reconciler owns the instance
        for a statement's lifetime and calls `update` on every re-parse, so `update` must change
        properties in place and never rebuild children, move focus or reset typed text (R10). */
    class RenderedComponent : public juce::Component
    {
    public:
        /** Apply new props. Called on the message thread, any number of times. */
        virtual void update (const ComponentProps&, const RenderContext&) = 0;

        /** The height this component wants at `width` (m3-rulings.md Ruling 11). The default is the current
            getHeight(). A container returns the sum of its laid-out children plus spacing; Task 7
            implements it for Stack and the text components. The Panel sizes the root to
            (viewport width, getPreferredHeight (width)) and scrolls when that is taller. */
        virtual int getPreferredHeight (int /*width*/)  { return getHeight(); }

        /** The width this component wants when it is laid out beside others (a row `Stack`, whose
            items are as wide as their content). At most `maxWidth` unless the content cannot be
            narrower. The default is the current getWidth(). */
        virtual int getPreferredWidth (int /*maxWidth*/)  { return getWidth(); }

        /** True for a component with a fixed design size (CSS `flex: none`): in a row `Stack` it is never shrunk below
            getPreferredWidth() to make room, so the fill-width items beside it (a Card, a SwitchGroup) absorb the
            shortfall. The default is false, so every standard component shrinks as the reference's flex items do. If the
            fixed items alone are wider than the row they overflow it (as CSS does) and the others shrink to nothing. */
        virtual bool keepsWidthInRow() const  { return false; }

        /** Set only by the Panel, on the current root: "the tree's preferred size changed". The Panel
            re-measures and re-sizes the root at once (or, mid-pass, leaves it to the post-pass layout). */
        std::function<void()> onPreferredSizeChanged;

        /** A component inside asked to be measured again since this one was last laid out (invalidatePreferredSize).
            Panel::layoutRoot clears it. */
        bool layoutStale = false;

        /** Call after a change to what getPreferredWidth() or getPreferredHeight() would return
            (new text, a new gap). It finds the outermost RenderedComponent (this one, if it has no
            RenderedComponent parent) and, if that has `onPreferredSizeChanged`, calls it: the Panel
            then re-sizes the root, which lays the whole tree out once. Without a handler (a tree not
            in a Panel) the outermost ancestor's resized() lays the tree out; a lone component with
            no handler does nothing (a freshly mounted child is laid out by its parent's setSlotChildren).
            Every RenderedComponent above this one is marked `layoutStale`: when their sizes come out the
            same, JUCE sends them no resized() (juce_Component.cpp setBounds), so the Panel lays them out again. */
        void invalidatePreferredSize()
        {
            RenderedComponent* outermost = this;

            for (auto* p = getParentComponent(); p != nullptr; p = p->getParentComponent())
                if (auto* r = dynamic_cast<RenderedComponent*> (p))
                {
                    outermost = r;
                    r->layoutStale = true;
                }

            if (outermost->onPreferredSizeChanged)
                outermost->onPreferredSizeChanged();
            else if (outermost != this)
                outermost->resized();
        }

        /** Mount the components of a slot prop (`Stack.children`, `Form.fields`, ...). The default
            adds them as children in order and lays them out in a column at full width, each at its
            own height. It never owns them: the reconciler does. A child that is no longer listed
            is removed from this component, not deleted. Null entries are skipped.

            The default holds the children of ONE slot and ignores the slot name: a component with
            several slots (`Form`: `fields` and `buttons`) must override it. An override of
            `resized()` replaces the default column layout, so a subclass that overrides it also
            lays out these children itself. */
        virtual void setSlotChildren (const juce::String& /*slot*/, const std::vector<juce::Component*>& children)
        {
            remountSlot (*this, mounted, children);
            resized();
        }

        /** The body of the default setSlotChildren, for a component that mounts a slot itself but follows the same rules:
            a child in `mounted` that is not in `children` is removed from `parent` (not deleted: the reconciler owns it);
            a child not yet in `parent` is added and shown, in order; null entries are skipped; `mounted` is left holding
            exactly the non-null `children`. It does not lay anything out: the caller does. */
        static void remountSlot (juce::Component& parent, std::vector<juce::Component::SafePointer<juce::Component>>& mounted,
                                 const std::vector<juce::Component*>& children)
        {
            for (auto& old : mounted)
                if (old != nullptr && std::find (children.begin(), children.end(), old.getComponent()) == children.end())
                    parent.removeChildComponent (old.getComponent());

            mounted.clear();

            for (auto* child : children)
            {
                if (child == nullptr)
                    continue;

                if (child->getParentComponent() != &parent)
                    parent.addAndMakeVisible (child);

                mounted.emplace_back (child);
            }
        }

        /** The accessible title (design 6.14), set here and on every focusable widget inside that is not
            itself a RenderedComponent (that one is titled by its own pass): a screen reader announces the
            focused widget. A button with text keeps that text as its title (a group item's label); any other
            focusable widget gets `title`. The one place that does it; the Reconciler calls it every pass. */
        void setAccessibleTitle (const juce::String& title)
        {
            setTitle (title);
            titleInner (*this, title);
        }

        /** Called before this component's slot children are reconciled, with a copy of the context
            they will get. A `Form` sets `formName` and `validation` here. Default: no change. */
        virtual void adjustChildContext (RenderContext&) {}

        /** Called for each slot group after `adjustChildContext`, with a copy of the context that slot's children get;
            the copy is per slot, so a change made for one slot never reaches a sibling slot. A card block sets
            `cardSlot` here. Default: no change. */
        virtual void adjustSlotContext (const juce::String& /*slot*/, RenderContext&) {}

        void resized() override
        {
            int y = 0;

            for (auto& child : mounted)
            {
                if (child == nullptr)
                    continue;

                child->setBounds (0, y, getWidth(), child->getHeight());
                y += child->getHeight();
            }
        }

    private:
        static void titleInner (juce::Component& parent, const juce::String& title)
        {
            for (auto* child : parent.getChildren())
            {
                if (dynamic_cast<RenderedComponent*> (child) != nullptr)
                    continue;

                if (child->getWantsKeyboardFocus())
                {
                    auto* button = dynamic_cast<juce::Button*> (child);

                    if (button == nullptr)
                        child->setTitle (title);
                    else if (button->getButtonText().isNotEmpty())
                        child->setTitle (button->getButtonText());
                    else if (child->getTitle().isEmpty())
                        child->setTitle (title);
                }

                titleInner (*child, title);
            }
        }

        std::vector<juce::Component::SafePointer<juce::Component>> mounted;
    };
}
