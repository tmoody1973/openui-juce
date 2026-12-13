#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

// Milestone 4, task 9: Modal and the Panel's overlay host. Reference behaviour: docs/plans/research/m4-reference-behaviour.md
// section 16; design 6.3, 6.3a, 6.3b.

namespace
{
    const char* const mdBound = "$show = false\n"
                                "root = Stack([opener, dlg])\n"
                                "opener = Button(\"Edit\", Action([@Set($show, true)]))\n"
                                "dlg = Modal(\"Edit Ticket\", $show, [f])\n"
                                "f = Form(\"edit\", Buttons([]), [fc])\n"
                                "fc = FormControl(\"Title\", titleInput)\n"
                                "titleInput = Input(\"title\", \"Title\")\n"
                                "note = \"x\"\n";

    render::ModalView* mdView (FmHarness& h)  { return dynamic_cast<render::ModalView*> (h.at ("dlg")); }

    bool mdOpen (FmHarness& h, render::ModalView& v)
    {
        auto& overlay = h.panel.overlay();
        return overlay.isShowing (v.modalContent()) && overlay.isVisible() && v.modalContent().getParentComponent() == &overlay;
    }

    /** This Modal is closed; with `overlayEmpty`, nothing else is shown either. */
    bool mdClosed (FmHarness& h, render::ModalView& v, bool overlayEmpty = true)
    {
        auto& overlay = h.panel.overlay();
        return ! overlay.isShowing (v.modalContent()) && v.modalContent().getParentComponent() == nullptr
               && (! overlayEmpty || (overlay.content() == nullptr && ! overlay.isVisible()));
    }

    /** A click on the opener: its action sets `$show` to true. */
    void mdClickOpener (FmHarness& h)
    {
        if (auto* b = fmFind<juce::Button> (h.at ("opener")))
            b->triggerClick();

        fmPump();
        h.panel.flushForTesting();
    }

    void mdEscape (FmHarness& h)
    {
        if (auto* peer = h.window.getPeer())
            peer->handleKeyPress (juce::KeyPress (juce::KeyPress::escapeKey));
        else
            h.panel.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));

        fmPump();   // the close's `$var = false` is posted, and a TextEditor posts its own Escape
        h.panel.flushForTesting();
    }

    bool mdFocusInside (render::ModalView& v)
    {
        auto* f = juce::Component::getCurrentlyFocusedComponent();
        return f != nullptr && (f == &v.modalContent() || v.modalContent().isParentOf (f));
    }

    juce::String mdStore (FmHarness& h)
    {
        return juce::JSON::toString (h.panel.runtime().store().values(), true) + juce::JSON::toString (h.formState (""), true);
    }
}

struct ModalTests : juce::UnitTest
{
    ModalTests() : juce::UnitTest ("Modal", "render") {}

    void runTest() override
    {
        beginTest ("boundOpenAndClose: @Set($show, true) opens; Escape closes and writes $show = false");
        {
            FmHarness h (true);
            const auto desktopWindows = juce::Desktop::getInstance().getNumComponents();
            h.load (mdBound);
            auto* v = mdView (h);
            expect (v != nullptr, "dlg is a Modal");

            if (v == nullptr)
                return;

            expect (mdClosed (h, *v), "closed while $show is false");
            expectEquals (h.at ("dlg")->getPreferredHeight (400), 0, "nothing in the flow");

            mdClickOpener (h);
            expect (mdOpen (h, *v), "the opener's @Set opened it");
            expect (h.panel.overlay().getParentComponent() == &h.panel, "the overlay is a child of the Panel");
            expectEquals (juce::Desktop::getInstance().getNumComponents(), desktopWindows, "no new OS window");
            expect (v->modalContent().getBounds().getWidth() > 100 && h.panel.overlay().getLocalBounds().contains (v->modalContent().getBounds()),
                    "the card sits inside the overlay");
            expect (h.at ("titleInput")->isShowing(), "its children are on screen");
            expect (mdFocusInside (*v), "focus moved into the modal");

            // The Panel's light look reaches the card (it is a child of the Panel, not a desktop window).
            const auto ground = v->modalContent().findColour (juce::ResizableWindow::backgroundColourId);
            expect (ground == h.panel.findColour (juce::ResizableWindow::backgroundColourId), "the card's ground is the Panel's");
            expectGreaterThan (fmLuminance (ground), 0.5, "and it is light");
            expectGreaterThan (fmContrast (v->modalContent().findColour (juce::Label::textColourId), ground), 4.5, "text on it reads at 4.5:1");

            mdEscape (h);
            expect (mdClosed (h, *v), "Escape closed it");
            expect (h.state ("$show").isBool() && ! (bool) h.state ("$show"), "and wrote $show = false");

            mdClickOpener (h);
            expect (mdOpen (h, *v), "opens again");
            v->closeButton().triggerClick();
            fmPump();
            h.panel.flushForTesting();
            expect (mdClosed (h, *v), "the close button closed it");
            expect (! (bool) h.state ("$show"), "and wrote $show = false");

            h.panel.setState ("$show", true);
            h.panel.flushForTesting();
            expect (mdOpen (h, *v), "a host write opens it too");
            h.panel.setState ("$show", false);
            h.panel.flushForTesting();
            expect (mdClosed (h, *v), "and closes it");
        }

        beginTest ("literalOpenIsLocal: Modal(\"t\", true, [...]) opens; closing writes nothing to the store");
        {
            FmHarness h (true);
            h.load ("root = Stack([dlg])\n"
                    "dlg = Modal(\"t\", true, [msg])\n"
                    "msg = TextContent(\"hello\")\n"
                    "note = \"x\"\n");
            auto* v = mdView (h);

            if (v == nullptr)
                return expect (false, "dlg is a Modal");

            expect (mdOpen (h, *v), "the literal opens it");
            const auto before = mdStore (h);
            mdEscape (h);
            expect (mdClosed (h, *v), "Escape closed it");
            expectEquals (mdStore (h), before, "nothing was written");

            h.patch ("note = \"y\"\n");
            expect (mdClosed (h, *v), "a re-parse does not reopen it (the literal did not change)");

            h.patch ("dlg = Modal(\"t\", false, [msg])\n");
            h.patch ("dlg = Modal(\"t\", true, [msg])\n");
            expect (mdOpen (h, *v), "a new literal is a new initial value");

            FmHarness none (true);
            none.load ("root = Stack([dlg])\ndlg = Modal(\"t\", null, [msg])\nmsg = TextContent(\"x\")\n");

            if (auto* nv = mdView (none))
                expect (mdClosed (none, *nv), "a null open: closed");
            else
                expect (false, "a Modal with a null open");
        }

        beginTest ("contentKeepsStateAcrossClose: typed text and the same Input survive close and reopen");
        {
            FmHarness h (true);
            h.load (mdBound);
            auto* v = mdView (h);

            if (v == nullptr)
                return expect (false, "dlg is a Modal");

            mdClickOpener (h);
            auto* input = h.at ("titleInput");
            auto* editor = fmEditor (input);

            if (editor == nullptr)
                return expect (false, "the Input has an editor");

            fmType (h, *editor, "abc");
            mdEscape (h);
            expect (mdClosed (h, *v));
            expect (input->getParentComponent() != nullptr && v->modalContent().isParentOf (input), "the closed Input stays in the card");

            mdClickOpener (h);
            expect (mdOpen (h, *v));
            expect (h.at ("titleInput") == input && fmEditor (input) == editor, "the same Input and editor");
            expectEquals (editor->getText(), juce::String ("abc"));
        }

        // Each patch rewrites only `note`, a statement nothing on screen reads: every pass re-parses and reconciles the
        // whole program, but no prop of the Modal or its content changes. What this proves is that a pass by itself
        // neither closes the Modal nor moves the focus; a pass that changes the Modal's own props is not covered here.
        beginTest ("openModalSurvivesReparse: open, 1,000 passes that patch an unrelated statement, still open with the focus inside");
        {
            FmHarness h (true);
            h.load (mdBound);
            auto* v = mdView (h);

            if (v == nullptr)
                return expect (false, "dlg is a Modal");

            mdClickOpener (h);
            auto* editor = fmEditor (h.at ("titleInput"));

            if (editor == nullptr)
                return expect (false, "the Input has an editor");

            editor->grabKeyboardFocus();
            const auto builds = h.panel.reconciler().builds();
            int closed = 0, lostFocus = 0;
            juce::String text = "x";

            for (int i = 0; i < 1000; ++i)
            {
                text << "x";
                h.patch ("note = \"" + text + "\"\n");
                closed += mdOpen (h, *v) ? 0 : 1;
                lostFocus += editor->hasKeyboardFocus (false) ? 0 : 1;
            }

            expectEquals (closed, 0, "open after every re-parse");
            expectEquals (lostFocus, 0, "the editor kept the focus");
            expectEquals (h.panel.reconciler().builds(), builds, "nothing was rebuilt");
        }

        beginTest ("removedWhileOpen: removing the Modal's statement leaves no overlay behind");
        {
            FmHarness h (true);
            h.load (mdBound);
            auto* v = mdView (h);

            if (v == nullptr)
                return expect (false, "dlg is a Modal");

            mdClickOpener (h);
            expect (mdOpen (h, *v));
            h.patch ("root = Stack([opener])\n");
            expect (h.at ("dlg") == nullptr, "the Modal is gone");
            expect (h.panel.overlay().content() == nullptr && ! h.panel.overlay().isVisible(), "the overlay is empty and hidden");
            expectEquals (h.panel.overlay().getNumChildComponents(), 0);
            mdEscape (h);   // nothing to dismiss: no crash
        }

        beginTest ("backdropClickCloses: a click on the dim closes it, a click on the card does not");
        {
            FmHarness h (true);
            h.load (mdBound);
            auto* v = mdView (h);

            if (v == nullptr)
                return expect (false, "dlg is a Modal");

            mdClickOpener (h);
            auto& overlay = h.panel.overlay();
            expect (overlay.getComponentAt (v->modalContent().getBounds().getCentre()) != &overlay, "the card takes its own clicks");
            const juce::Point<float> corner (2.0f, 2.0f);
            expect (overlay.getComponentAt (corner.roundToInt()) == &overlay, "the corner is backdrop");
            const auto now = juce::Time::getCurrentTime();
            const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), corner, juce::ModifierKeys::leftButtonModifier,
                                      juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                                      juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY,
                                      &overlay, &overlay, now, corner, now, 1, false);
            overlay.mouseDown (e);
            fmPump();
            h.panel.flushForTesting();
            expect (mdClosed (h, *v), "closed");
            expect (! (bool) h.state ("$show"), "and wrote $show = false");
        }

        beginTest ("focusReturnsToOpener: closing gives the focus back to the button that opened it");
        {
            FmHarness h (true);
            h.load (mdBound);
            auto* v = mdView (h);
            auto* opener = fmFind<juce::Button> (h.at ("opener"));

            if (v == nullptr || opener == nullptr)
                return expect (false, "dlg is a Modal and opener a button");

            opener->grabKeyboardFocus();
            expect (opener->hasKeyboardFocus (false));
            mdClickOpener (h);
            expect (mdFocusInside (*v), "focus is inside the open modal");
            mdEscape (h);
            expect (opener->hasKeyboardFocus (false), "focus is back on the opener");
        }

        beginTest ("escapeInsideInputCloses: Escape typed in a focused Input closes the bound Modal and writes $show = false");
        {
            FmHarness h (true);
            h.load (mdBound);
            auto* v = mdView (h);
            mdClickOpener (h);
            auto* editor = fmEditor (h.at ("titleInput"));

            if (v == nullptr || editor == nullptr)
                return expect (false, "dlg is a Modal with an Input");

            editor->grabKeyboardFocus();
            expect (editor->hasKeyboardFocus (false), "the editor has the focus");
            mdEscape (h);   // through the peer: the focused editor gets the key first and consumes it
            expect (mdClosed (h, *v), "closed");
            expect (h.state ("$show").isBool() && ! (bool) h.state ("$show"), "and wrote $show = false");
        }

        beginTest ("secondModalReplacesFirst: B opened from inside A closes A with a posted write; closing B returns focus");
        {
            FmHarness h (true);
            h.load ("$a = false\n$b = false\n"
                    "root = Stack([openA, dlgA, dlgB])\n"
                    "openA = Button(\"Open A\", Action([@Set($a, true)]))\n"
                    "dlgA = Modal(\"A\", $a, [Buttons([openB])])\n"
                    "openB = Button(\"Open B\", Action([@Set($b, true)]))\n"
                    "dlgB = Modal(\"B\", $b, [msgB])\n"
                    "msgB = TextContent(\"b\")\n");
            auto* a = dynamic_cast<render::ModalView*> (h.at ("dlgA"));
            auto* b = dynamic_cast<render::ModalView*> (h.at ("dlgB"));
            auto* openA = fmFind<juce::Button> (h.at ("openA"));

            if (a == nullptr || b == nullptr || openA == nullptr)
                return expect (false, "two Modals and two openers");

            openA->grabKeyboardFocus();
            openA->triggerClick();
            fmPump();
            h.panel.flushForTesting();
            expect (mdOpen (h, *a), "A is open");

            // B's update runs in the next pass; replacing A must not write the store inside that pass.
            h.panel.setState ("$b", true);   // as openB's action does, without a pump that could run a posted write early
            h.panel.flushForTesting();
            expect (mdOpen (h, *b) && mdClosed (h, *a, false), "B replaced A");
            expect ((bool) h.state ("$a"), "nothing written inside the pass");

            fmPump();
            h.panel.flushForTesting();
            expect (h.state ("$a").isBool() && ! (bool) h.state ("$a"), "$a = false once the posted write ran");
            expect (mdOpen (h, *b) && mdClosed (h, *a, false), "B still open, A still closed");
            expect (mdFocusInside (*b), "the focus is inside B");

            mdEscape (h);
            expect (mdClosed (h, *b) && ! (bool) h.state ("$b"), "Escape closed B");
            expect (openA->hasKeyboardFocus (false), "focus went back to the button that opened the first modal");
        }

        beginTest ("modalTakesNoGapInStack: Stack [a, modal, b] lays out as Stack [a, b]");
        {
            FmHarness with, without;
            with.load ("root = Stack([a, dlg, b])\na = TextContent(\"one\")\ndlg = Modal(\"t\", false, [m])\n"
                       "m = TextContent(\"m\")\nb = TextContent(\"two\")\n");
            without.load ("root = Stack([a, b])\na = TextContent(\"one\")\nb = TextContent(\"two\")\n");
            auto* rootWith = with.at ("root");
            auto* rootWithout = without.at ("root");

            if (rootWith == nullptr || rootWithout == nullptr)
                return expect (false, "both roots");

            expectEquals (rootWith->getPreferredHeight (400), rootWithout->getPreferredHeight (400), "same height");
            expectEquals (with.at ("a")->getBounds().toString(), without.at ("a")->getBounds().toString(), "a in the same place");
            expectEquals (with.at ("b")->getBounds().toString(), without.at ("b")->getBounds().toString(), "b in the same place");

            FmHarness row;
            row.load ("root = Stack([a, dlg], \"row\")\na = Button(\"one\")\ndlg = Modal(\"t\", false, [m])\nm = TextContent(\"m\")\n");
            FmHarness rowAlone;
            rowAlone.load ("root = Stack([a], \"row\")\na = Button(\"one\")\n");
            expectEquals (row.at ("root")->getPreferredWidth (400), rowAlone.at ("root")->getPreferredWidth (400), "a row adds no gap either");
        }

        beginTest ("closeWhileStatementOpenIsHeld: closed at once, $show written only when the statement closes");
        {
            FmHarness h (true);
            h.panel.push ("$show = true\nroot = Stack([dlg])\nmsg = TextContent(\"hi\")\ndlg = Modal(\"Edit\", $show, [msg]");
            h.panel.flushForTesting();
            auto* v = mdView (h);

            if (v == nullptr)
                return expect (false, "dlg is a Modal while its statement streams");

            expect (mdOpen (h, *v), "open while streaming");
            mdEscape (h);
            expect (mdClosed (h, *v), "closed at once");
            expect ((bool) h.state ("$show"), "nothing written while the statement is open");
            h.panel.push (", \"md\"");
            h.panel.flushForTesting();
            expect (mdClosed (h, *v), "a re-parse while open does not reopen it");
            h.panel.push (")\n");
            h.panel.end();
            h.panel.flushForTesting();
            fmPump();
            h.panel.flushForTesting();
            expect (h.state ("$show").isBool() && ! (bool) h.state ("$show"), "$show = false once the statement closed");
            expect (mdClosed (h, *v), "still closed");
        }
    }
};

static ModalTests modalTests;
