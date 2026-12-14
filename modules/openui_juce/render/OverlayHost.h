#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace openui::render
{
    /** The Panel's overlay layer (design 6.3): a child component of the Panel, above its viewport, covering it, hidden while
        nothing is shown. Modal shows its card here, and ImageGallery its full-size preview. It is never a desktop window
        (global constraint: a pop-up never opens a separate OS window); as a child of the Panel it draws in the Panel's look.

        One overlay at a time. Escape (when no pop-up menu is open), or a click on the dimmed backdrop, hides the content
        and then calls its `onDismiss`. A second `show` hides the first content the same way (its `onDismiss` runs, last).
        `hide`, called by the owner, does not call `onDismiss`. The content is never owned: its owner must `hide` it before
        destroying it. Focus moves into the content on show and back to `returnFocusTo` (if it is still alive and showing)
        on hide. While shown it is a keyboard focus container, so Tab stays inside the overlay. Message thread only. */
    class OverlayHost : public juce::Component, private juce::ComponentListener
    {
    public:
        OverlayHost();
        ~OverlayHost() override;   // the content's owner holds this host by SafePointer; ends any popover (it listens to its anchor)

        void show (juce::Component& content, juce::Component* returnFocusTo, std::function<void()> onDismiss);
        void hide (juce::Component& content);
        bool isShowing (const juce::Component&) const;
        using juce::Component::isShowing;

        /** The content shown now, or null. */
        juce::Component* content() const  { return current.getComponent(); }

        /** As Escape or a backdrop click: hides the content, then calls its `onDismiss`. Nothing shown: nothing happens. */
        void dismiss();

        /** Escape: closes an open pop-up menu first (a Select's list), else dismisses the content. The Panel sends its own
            Escape here, so Escape anywhere in the Panel closes a Modal. */
        bool keyPressed (const juce::KeyPress&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void paint (juce::Graphics&) override;
        void resized() override;

        /** The popover layer (a date picker's calendar): one transient component, owned here, placed 5 px below `anchor`
            (above it when there is no room below), clamped to the host, and painted above an open overlay content. It sizes
            itself: the content's own size is used. Escape or a mouse-down outside closes it first, leaving the overlay
            content open, and then calls `onDismiss`. A second `showPopover` replaces the first (its `onDismiss` runs, last).
            An anchor deleted while it is open dismisses it the same way. `hidePopover`, called by the owner, does not call
            `onDismiss`. It is a child of the host, never a desktop window. Message thread only. */
        void showPopover (std::unique_ptr<juce::Component> content, juce::Component& anchor, std::function<void()> onDismiss);
        void hidePopover();
        bool isPopoverShowing() const  { return popover != nullptr; }
        juce::Component* popoverContent() const  { return popover.get(); }

    private:
        struct Scrim;
        struct AnchorWatcher;
        void componentBeingDeleted (juce::Component&) override;
        void componentMovedOrResized (juce::Component&, bool wasMoved, bool wasResized) override;
        void componentVisibilityChanged (juce::Component&) override;
        void componentParentHierarchyChanged (juce::Component&) override;
        void dismissPopover();
        void closePopover();
        void layoutPopover();
        void raisePopover();

        std::unique_ptr<juce::Component> popover;
        std::unique_ptr<Scrim> popoverScrim;
        std::unique_ptr<AnchorWatcher> anchorWatcher;   // an open popover only: sees the anchor's ancestors move, scroll or hide
        juce::Component::SafePointer<juce::Component> popoverAnchor;
        std::function<void()> onDismissPopover;

        juce::Component::SafePointer<juce::Component> current, returnFocus;
        std::function<void()> onDismissCurrent;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OverlayHost)
    };
}
