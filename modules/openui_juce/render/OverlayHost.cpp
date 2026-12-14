#include "OverlayHost.h"

namespace openui::render
{
    namespace
    {
        constexpr float ohBackdropAlpha = 0.4f;   // the dim over the Panel while something is shown

        /** Escape's first job (the Panel's rule since Milestone 3): close an open Select list. The focused ComboBox gets the
            key first and does not use it; hidePopup also clears its own "menu open" flag, which dismissing alone leaves set. */
        bool ohDismissMenus()
        {
            if (auto* box = dynamic_cast<juce::ComboBox*> (juce::Component::getCurrentlyFocusedComponent()))
                box->hidePopup();

            return juce::PopupMenu::dismissAllActiveMenus();
        }
    }

    /** Transparent, over the whole host while a popover is open: a mouse-down anywhere outside the popover lands here. */
    struct OverlayHost::Scrim : juce::Component
    {
        std::function<void()> onDown;
        void mouseDown (const juce::MouseEvent&) override  { if (auto cb = onDown) cb(); }   // a copy: the callback destroys this
    };

    /** Watches the anchor and every ancestor (juce_ComponentMovementWatcher.h:55), which the anchor's own listener cannot:
        a Viewport scroll or a Card above growing moves the anchor without touching its bounds, and a hidden Tab hides it
        without clearing its own flag. Moves re-place the popover; an anchor no longer showing closes it, later, because
        the watcher is destroyed by the close and must not be inside its own callback then. */
    struct OverlayHost::AnchorWatcher : juce::ComponentMovementWatcher
    {
        AnchorWatcher (OverlayHost& h, juce::Component& anchor) : juce::ComponentMovementWatcher (&anchor), host (h) {}

        void componentMovedOrResized (bool, bool) override  { host.layoutPopover(); }
        void componentPeerChanged() override  {}

        void componentVisibilityChanged() override
        {
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<OverlayHost> (&host)]
            {
                if (safe != nullptr && safe->popoverAnchor != nullptr && ! safe->popoverAnchor->isShowing())
                    safe->dismissPopover();
            });
        }

        using juce::ComponentMovementWatcher::componentVisibilityChanged;
        OverlayHost& host;
    };

    OverlayHost::OverlayHost()
    {
        setVisible (false);
        setFocusContainerType (FocusContainerType::keyboardFocusContainer);   // Tab stays inside (juce_Component.h:1411)
    }

    OverlayHost::~OverlayHost()
    {
        closePopover();   // stop listening: the anchor may outlive this host (the host dies before the Panel's components)
    }

    void OverlayHost::show (juce::Component& content, juce::Component* returnFocusTo, std::function<void()> onDismiss)
    {
        JUCE_ASSERT_MESSAGE_THREAD

        if (current == &content)
        {
            onDismissCurrent = std::move (onDismiss);
            return;
        }

        // A second show replaces the first. Focus then goes back to where the first came from, not into its content.
        juce::Component::SafePointer<juce::Component> back (returnFocusTo);
        std::function<void()> replaced;

        if (auto* old = current.getComponent())
        {
            if (back == nullptr || back == old || old->isParentOf (back))
                back = returnFocus;

            replaced = std::move (onDismissCurrent);
            removeChildComponent (old);
        }

        current = &content;
        returnFocus = back;
        onDismissCurrent = std::move (onDismiss);
        addAndMakeVisible (content);
        setVisible (true);
        toFront (false);   // above the viewport and the tooltip window, both siblings

        raisePopover();   // a popover stays above the new content
        repaint();        // the dim appears even when the host was already up for a popover

        if (content.isShowing())   // grabKeyboardFocus does nothing off screen (juce_Component.cpp:3034)
            content.grabKeyboardFocus();

        if (replaced)
            replaced();   // last: the old owner may write state
    }

    void OverlayHost::hide (juce::Component& content)
    {
        JUCE_ASSERT_MESSAGE_THREAD

        if (current != &content)
            return;

        const auto back = returnFocus;
        current = nullptr;
        returnFocus = nullptr;
        onDismissCurrent = nullptr;
        removeChildComponent (&content);   // gives away the content's focus (juce_Component.cpp:1584-1595)
        setVisible (popover != nullptr);   // an open popover keeps the host (and its scrim) up
        repaint();                         // removeChildComponent repaints only the child's area; the dim covers all

        if (back != nullptr && back->isShowing() && back->isEnabled() && back->getWantsKeyboardFocus())
            back->grabKeyboardFocus();
    }

    bool OverlayHost::isShowing (const juce::Component& content) const
    {
        return current != nullptr && current.getComponent() == &content;
    }

    void OverlayHost::dismiss()
    {
        auto* shown = current.getComponent();

        if (shown == nullptr)
            return;

        auto callback = std::move (onDismissCurrent);
        hide (*shown);

        if (callback)
            callback();   // last: it may write state, and a write may lead the host to delete the Panel
    }

    bool OverlayHost::keyPressed (const juce::KeyPress& key)
    {
        if (! key.isKeyCode (juce::KeyPress::escapeKey))
            return false;

        if (ohDismissMenus())
            return true;

        if (popover != nullptr)
        {
            dismissPopover();   // first: the Modal under it stays open
            return true;
        }

        if (current == nullptr)
            return false;

        dismiss();
        return true;
    }

    void OverlayHost::mouseDown (const juce::MouseEvent&)
    {
        dismiss();   // only the backdrop reaches here: JUCE does not pass a child's clicks to its parent
    }

    void OverlayHost::paint (juce::Graphics& g)
    {
        if (current == nullptr)
            return;   // a popover alone does not dim the Panel

        g.fillAll (theme::themeOf (*this).display.withAlpha (ohBackdropAlpha));   // the scrim: the near-black display surface
    }

    void OverlayHost::resized()
    {
        if (popoverScrim != nullptr)
            popoverScrim->setBounds (getLocalBounds());

        layoutPopover();
    }

    void OverlayHost::raisePopover()
    {
        if (popover == nullptr)
            return;

        popoverScrim->toFront (false);
        popover->toFront (false);
    }

    void OverlayHost::layoutPopover()
    {
        if (popover == nullptr || popoverAnchor == nullptr)
            return;

        constexpr int gap = 5;   // between the anchor and the popover
        const auto area = getLocalBounds();
        const auto anchor = getLocalArea (popoverAnchor.getComponent(), popoverAnchor->getLocalBounds());
        const int w = juce::jmin (popover->getWidth(), area.getWidth());
        const int h = juce::jmin (popover->getHeight(), area.getHeight());
        int y = anchor.getBottom() + gap;

        if (y + h > area.getBottom() && anchor.getY() - gap - h >= area.getY())
            y = anchor.getY() - gap - h;   // no room below, room above

        const int x = juce::jlimit (area.getX(), juce::jmax (area.getX(), area.getRight() - w), anchor.getX());
        popover->setBounds (x, juce::jlimit (area.getY(), juce::jmax (area.getY(), area.getBottom() - h), y), w, h);
    }

    void OverlayHost::showPopover (std::unique_ptr<juce::Component> content, juce::Component& anchor, std::function<void()> onDismiss)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        jassert (content != nullptr);

        auto replaced = std::move (onDismissPopover);
        closePopover();

        popover = std::move (content);
        popoverAnchor = &anchor;
        anchor.addComponentListener (this);
        onDismissPopover = std::move (onDismiss);
        popoverScrim = std::make_unique<Scrim>();   // a child only while a popover is open: an idle host has no children
        popoverScrim->onDown = [this] { dismissPopover(); };
        popoverScrim->setBounds (getLocalBounds());
        addAndMakeVisible (*popoverScrim);
        addAndMakeVisible (*popover);
        anchorWatcher = std::make_unique<AnchorWatcher> (*this, anchor);
        setVisible (true);
        toFront (false);
        layoutPopover();
        raisePopover();

        if (popover->isShowing() && popover->getWantsKeyboardFocus())
            popover->grabKeyboardFocus();

        if (replaced)
            replaced();   // last: the old owner may write state
    }

    void OverlayHost::closePopover()
    {
        anchorWatcher.reset();
        if (popoverAnchor != nullptr)
            popoverAnchor->removeComponentListener (this);

        popoverAnchor = nullptr;
        onDismissPopover = nullptr;

        if (popover != nullptr)
            removeChildComponent (popover.get());

        popover.reset();
        popoverScrim.reset();   // a Component's destructor removes it from the host
    }

    void OverlayHost::hidePopover()
    {
        JUCE_ASSERT_MESSAGE_THREAD

        if (popover == nullptr)
            return;

        closePopover();
        setVisible (current != nullptr);
    }

    void OverlayHost::dismissPopover()
    {
        if (popover == nullptr)
            return;

        auto callback = std::move (onDismissPopover);
        hidePopover();

        if (callback)
            callback();   // last, as dismiss(): it may write state
    }

    void OverlayHost::componentBeingDeleted (juce::Component& deleted)
    {
        if (&deleted == popoverAnchor.getComponent())
            dismissPopover();
    }

    void OverlayHost::componentMovedOrResized (juce::Component& moved, bool, bool)
    {
        if (&moved == popoverAnchor.getComponent())
            layoutPopover();
    }

    void OverlayHost::componentVisibilityChanged (juce::Component& changed)
    {
        if (&changed == popoverAnchor.getComponent() && ! changed.isVisible())
            dismissPopover();
    }

    void OverlayHost::componentParentHierarchyChanged (juce::Component& changed)
    {
        if (&changed != popoverAnchor.getComponent())
            return;

        if (changed.getParentComponent() == nullptr)
            dismissPopover();   // taken out of the tree: nothing to hang from
        else
            layoutPopover();
    }
}
