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

    OverlayHost::OverlayHost()
    {
        setVisible (false);
        setFocusContainerType (FocusContainerType::keyboardFocusContainer);   // Tab stays inside (juce_Component.h:1411)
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
        setVisible (false);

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
        g.fillAll (theme::themeOf (*this).display.withAlpha (ohBackdropAlpha));   // the scrim: the near-black display surface
    }
}
