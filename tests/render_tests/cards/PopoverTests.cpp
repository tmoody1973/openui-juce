#include "../FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

// Milestone 5, task 3.1: the popover layer in the overlay host (a date picker's calendar opens here, above any Modal,
// never in a new OS window). Review Focus 3: a theme switch keeps both open on the same instances.

namespace
{
    struct PopRig
    {
        explicit PopRig (bool shown = false) : h (shown), modal (std::make_unique<juce::Component>()), anchor (std::make_unique<juce::Component>())
        {
            h.panel.addAndMakeVisible (*anchor);
            anchor->setBounds (20, 20, 80, 24);
            modal->setSize (300, 200);
        }

        ~PopRig()
        {
            h.panel.overlay().hidePopover();
            h.panel.overlay().hide (*modal);
        }

        void showModal()
        {
            h.panel.overlay().show (*modal, nullptr, [this] { ++modalDismissed; });
        }

        juce::Component* showPopover (int w = 200, int hgt = 150)
        {
            auto content = std::make_unique<juce::Component>();
            content->setSize (w, hgt);
            auto* raw = content.get();
            h.panel.overlay().showPopover (std::move (content), *anchor, [this] { ++popDismissed; });
            return raw;
        }

        void clickAt (juce::Point<int> p)
        {
            auto& overlay = h.panel.overlay();
            auto* target = overlay.getComponentAt (p);
            auto source = juce::Desktop::getInstance().getMainMouseSource();
            const auto at = (target != nullptr ? target->getLocalPoint (&overlay, p) : p).toFloat();
            if (target != nullptr)
                target->mouseDown (juce::MouseEvent (source, at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                     target, target, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, false));
        }

        FmHarness h;
        std::unique_ptr<juce::Component> modal, anchor;
        int modalDismissed = 0, popDismissed = 0;
    };

    int indexOf (juce::Component& parent, juce::Component* child)  { return parent.getIndexOfChildComponent (child); }
}

struct PopoverTests : juce::UnitTest
{
    PopoverTests() : juce::UnitTest ("Popover", "render") {}

    void runTest() override
    {
        beginTest ("popoverPlacement: 5 px below the anchor, above when no room, clamped to the host");
        {
            PopRig r;
            auto* p = r.showPopover();
            expect (r.h.panel.overlay().isPopoverShowing() && r.h.panel.overlay().popoverContent() == p, "shown");
            expect (p->getParentComponent() == &r.h.panel.overlay(), "a child of the host");
            expectEquals (p->getY(), 20 + 24 + 5, "5 px below");
            expectEquals (p->getX(), 20, "left edge of the anchor");

            r.anchor->setBounds (400, 620, 80, 24);   // bottom-right: no room below, and it overflows right
            r.h.panel.overlay().resized();
            expectEquals (p->getBottom(), 620 - 5, "above, 5 px clear");
            expect (r.h.panel.overlay().getLocalBounds().contains (p->getBounds()), "clamped inside the host");
        }

        beginTest ("popoverAboveModal: painted above an open Modal, also when the Modal shows later");
        {
            PopRig r;
            r.showModal();
            auto* p = r.showPopover();
            expect (indexOf (r.h.panel.overlay(), p) > indexOf (r.h.panel.overlay(), r.modal.get()), "popover is above the modal");

            auto second = std::make_unique<juce::Component>();
            second->setSize (100, 100);
            r.h.panel.overlay().show (*second, nullptr, nullptr);
            expect (indexOf (r.h.panel.overlay(), p) > indexOf (r.h.panel.overlay(), second.get()), "still above a replacing Modal");
            r.h.panel.overlay().hide (*second);
        }

        beginTest ("escapeClosesPopoverNotModal");
        {
            PopRig r;
            r.showModal();
            r.showPopover();
            expect (r.h.panel.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)), "Escape is used");
            expect (! r.h.panel.overlay().isPopoverShowing(), "popover closed");
            expectEquals (r.popDismissed, 1, "its onDismiss ran once");
            expect (r.h.panel.overlay().isShowing (*r.modal) && r.modalDismissed == 0, "the Modal stayed open");
            expect (r.h.panel.overlay().isVisible(), "host still up for the Modal");

            r.h.panel.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
            expect (! r.h.panel.overlay().isShowing (*r.modal) && r.modalDismissed == 1, "a second Escape closes the Modal");
        }

        beginTest ("outsideClickClosesPopover: a click on the popover itself does not");
        {
            PopRig r;
            r.showModal();
            auto* p = r.showPopover();
            r.clickAt (p->getBounds().getCentre());
            expect (r.h.panel.overlay().isPopoverShowing(), "a click inside stays open");
            r.clickAt ({ 395, 600 });
            expect (! r.h.panel.overlay().isPopoverShowing() && r.popDismissed == 1, "a click outside closes it");
            expect (r.h.panel.overlay().isShowing (*r.modal) && r.modalDismissed == 0, "the Modal stayed open");
        }

        beginTest ("popoverAloneHidesHost: no Modal, closing the popover hides the host and it does not dim");
        {
            PopRig r;
            r.showPopover();
            expect (r.h.panel.overlay().isVisible(), "host up for the popover");
            r.h.panel.overlay().hidePopover();
            expect (! r.h.panel.overlay().isVisible() && r.popDismissed == 0, "owner hide: host hidden, no onDismiss");
        }

        beginTest ("secondPopoverReplacesFirst");
        {
            PopRig r;
            auto* a = r.showPopover();
            juce::Component::SafePointer<juce::Component> first (a);
            auto* b = r.showPopover (120, 90);
            expect (first == nullptr, "the first was destroyed");
            expect (r.h.panel.overlay().popoverContent() == b, "the second is current");
            expectEquals (r.popDismissed, 1, "the first's onDismiss ran");
        }

        beginTest ("anchorDeletedDismissesPopover");
        {
            PopRig r;
            r.showModal();
            r.showPopover();
            r.anchor.reset();
            expect (! r.h.panel.overlay().isPopoverShowing(), "dismissed");
            expectEquals (r.popDismissed, 1, "onDismiss ran");
            expect (r.h.panel.overlay().isShowing (*r.modal), "the Modal stayed open");
        }

        beginTest ("noNewDesktopWindow");
        {
            PopRig r;
            const auto before = juce::Desktop::getInstance().getNumComponents();
            r.showModal();
            r.showPopover();
            expectEquals (juce::Desktop::getInstance().getNumComponents(), before, "no OS window while open");
        }

        beginTest ("panelDestroyedWithPopoverOpen: the anchor outliving the Panel is safe and calls nothing");
        {
            int dismissed = 0;
            auto anchor = std::make_unique<juce::Component>();
            anchor->setBounds (20, 20, 80, 24);
            {
                auto h = std::make_unique<FmHarness>();
                auto content = std::make_unique<juce::Component>();
                content->setSize (100, 80);
                h->panel.overlay().showPopover (std::move (content), *anchor, [&dismissed] { ++dismissed; });
            }
            anchor.reset();   // use-after-free if the destroyed host still listened
            expectEquals (dismissed, 0, "nothing called after the owner went");
        }

        beginTest ("popoverFollowsAnchor: a real move or resize repositions it; hiding the anchor dismisses it");
        {
            PopRig r;
            auto* p = r.showPopover();
            r.anchor->setBounds (40, 100, 80, 24);   // a real JUCE event, no manual resized()
            expectEquals (p->getY(), 100 + 24 + 5, "followed the move");
            expectEquals (p->getX(), 40, "and the x");
            r.anchor->setSize (80, 40);
            expectEquals (p->getY(), 100 + 40 + 5, "followed the resize");
            r.anchor->setVisible (false);
            fmPump();   // the dismissal is asynchronous now: the AnchorWatcher is the only watcher of the anchor's visibility
            expect (! r.h.panel.overlay().isPopoverShowing() && r.popDismissed == 1, "hidden anchor dismisses it");
        }

        beginTest ("popoverFollowsAncestorScroll: a Viewport scroll moves the popover with the anchor");
        {
            PopRig r;
            juce::Viewport vp;
            juce::Component content;
            content.setSize (300, 1000);
            vp.setViewedComponent (&content, false);
            r.h.panel.addAndMakeVisible (vp);
            vp.setBounds (0, 0, 300, 300);
            r.anchor->setBounds (20, 100, 80, 24);
            content.addAndMakeVisible (*r.anchor);
            auto* p = r.showPopover();
            expectEquals (p->getY(), 100 + 24 + 5, "placed under the anchor");
            vp.setViewPosition (0, 50);
            expectEquals (p->getY(), 50 + 24 + 5, "followed the scroll");
            content.removeChildComponent (r.anchor.get());
            r.h.panel.overlay().hidePopover();
        }

        beginTest ("popoverFollowsAncestorMove: a Card above growing moves the field and the popover follows");
        {
            PopRig r;
            juce::Component card;
            r.h.panel.addAndMakeVisible (card);
            card.setBounds (0, 0, 300, 300);
            r.anchor->setBounds (20, 100, 80, 24);
            card.addAndMakeVisible (*r.anchor);
            auto* p = r.showPopover();
            card.setTopLeftPosition (0, 40);   // the anchor's own bounds are unchanged
            expectEquals (p->getY(), 40 + 100 + 24 + 5, "followed the ancestor");
            card.removeChildComponent (r.anchor.get());
            r.h.panel.overlay().hidePopover();
        }

        beginTest ("ancestorHiddenDismisses: a tab switch hiding an ancestor closes the popover");
        {
            auto r = std::make_unique<PopRig> (true);
            juce::Component tab;
            r->h.panel.addAndMakeVisible (tab);
            tab.setBounds (0, 0, 300, 300);
            r->anchor->setBounds (20, 100, 80, 24);
            tab.addAndMakeVisible (*r->anchor);
            r->showPopover();
            expect (r->anchor->isShowing(), "the anchor is on screen (shown harness)");
            tab.setVisible (false);
            fmPump();
            expect (! r->h.panel.overlay().isPopoverShowing() && r->popDismissed == 1, "dismissed");
            tab.removeChildComponent (r->anchor.get());
        }

        beginTest ("dimFollowsModal: the host repaints when the Modal appears or goes while a popover stays");
        {
            PopRig r;
            auto& host = r.h.panel.overlay();
            host.setBufferedToImage (true);   // a stale picture then shows a missing repaint()
            auto dimAt = [&host]
            {
                juce::Image img (juce::Image::ARGB, host.getWidth(), host.getHeight(), true);
                juce::Graphics g (img);
                host.paintEntireComponent (g, false);
                return img.getPixelAt (host.getWidth() - 2, host.getHeight() - 2).getAlpha();
            };
            r.showPopover();
            expectEquals ((int) dimAt(), 0, "popover alone does not dim");
            r.showModal();
            expect (dimAt() > 0, "a Modal shown under the popover dims");
            host.hide (*r.modal);
            expectEquals ((int) dimAt(), 0, "the dim is gone once the Modal is");
            host.setBufferedToImage (false);
        }

        beginTest ("themeSwitchKeepsPopoverAboveModal");
        {
            PopRig r;
            r.showModal();
            auto* p = r.showPopover();
            const auto before = theme::themeOf (*p).ground;
            r.h.panel.setTheme (theme::Theme::dark);
            fmPump();
            expect (r.h.panel.overlay().popoverContent() == p && r.h.panel.overlay().isShowing (*r.modal), "same instances");
            expect (indexOf (r.h.panel.overlay(), p) > indexOf (r.h.panel.overlay(), r.modal.get()), "still above the Modal");
            expect (theme::themeOf (*p).ground != before, "it reads the new tokens");
            r.h.panel.setTheme (theme::Theme::light);
        }
    }
};

static PopoverTests popoverTests;
