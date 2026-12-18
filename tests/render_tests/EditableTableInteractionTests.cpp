#include "EditableTableTestHelpers.h"

using namespace openui;
using namespace openui::formtest;
using namespace openui::ettest;

// Milestone 4 task 6: EditableTable on a real window: pointer, focus, pop-ups and overlays (reference behaviour report
// section 11, "blur commits; clicking outside the table deselects"). Shared helpers: EditableTableTestHelpers.h.

namespace
{
    /** A plain component that takes no keyboard focus and counts the mouse-downs that reach it. */
    struct EtHit final : juce::Component
    {
        void mouseDown (const juce::MouseEvent&) override  { ++downs; }
        int downs = 0;
    };

    /** A real click: a mouse down (and up) through the window's peer, so JUCE finds the component under the point and runs
        its whole dispatch (focus, the component, global mouse listeners). `p` is in the window's coordinates. The window
        must be the topmost one at that point (etOnTop): JUCE finds no component under it otherwise. */
    void etPeerClick (juce::Component& window, juce::Point<int> p, bool up = true)
    {
        auto* peer = window.getPeer();

        if (peer == nullptr)
            return;

        const auto send = [&] (juce::ModifierKeys mods)
        {
            peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, p.toFloat(), mods,
                                    juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                                    juce::Time::currentTimeMillis());
        };

        send (juce::ModifierKeys::leftButtonModifier);

        if (up)
            send (juce::ModifierKeys());
    }

    /** Keeps the harness window above other apps' windows and waits (up to a second) until the window server reports it
        as the topmost window at its centre: JUCE's hit test asks exactly that (NSViewComponentPeer::contains). */
    bool etOnTop (juce::Component& window)
    {
        window.setAlwaysOnTop (true);
        auto* peer = window.getPeer();

        for (int i = 0; i < 50 && peer != nullptr && ! peer->contains (window.getLocalBounds().getCentre(), true); ++i)
        {
            juce::Thread::sleep (20);
            fmPump();
        }

        return peer != nullptr && peer->contains (window.getLocalBounds().getCentre(), true);
    }

    juce::Point<int> etCentreIn (juce::Component& window, juce::Component& c)
    {
        return window.getLocalPoint (&c, c.getLocalBounds().getCentre());
    }
}

struct EditableTableInteractionTests : juce::UnitTest
{
    EditableTableInteractionTests() : juce::UnitTest ("EditableTable interaction", "render") {}

    void runTest() override
    {
        beginTest ("popupsStayInTheWindow: the look a Select cell's and an M3 Select's ComboBox really uses parents its menu inside the window");
        {
            FmHarness h (true);
            h.load (etRoster);
            auto* v = etView (h.at ("tbl"));
            juce::Label label;

            if (v != nullptr)
            {
                v->clickCell (0, 1);
                v->clickCell (0, 1);
                auto* combo = v->cellCombo();
                expect (combo != nullptr);

                if (combo != nullptr)
                {
                    auto* parent = combo->getLookAndFeel().getOptionsForComboBoxPopupMenu (*combo, label).getParentComponent();
                    expect (parent != nullptr && parent->isParentOf (combo), "the cell's pop-up has a parent that contains the combo");
                }
            }

            FmHarness s (true);
            s.load ("root = Select(\"c\", [SelectItem(\"a\", \"A\")], \"Pick one\")\n");

            if (auto* combo = fmCombo (s.at ("root")))
            {
                auto* parent = combo->getLookAndFeel().getOptionsForComboBoxPopupMenu (*combo, label).getParentComponent();
                expect (parent != nullptr && parent->isParentOf (combo), "the Select's pop-up has a parent that contains the combo");
            }
            else
            {
                expect (false, "the Select has a ComboBox");
            }
        }

        beginTest ("urlTooltipAndLink: the warning mark carries the tooltip; only a valid http(s) link opens");
        {
            FmHarness h;
            h.load (etNumbers);
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                juce::StringArray opened;
                v->setUrlLauncher ([&opened] (const juce::String& u) { opened.add (u); });
                expect (v->urlMark (0, 2) == nullptr, "a valid URL has no mark");
                expect (v->linkClick (0, 2), "a click on a valid https link opens it");
                expectEquals (opened.joinIntoString ("|"), juce::String ("https://example.com"));

                for (const auto* bad : { "javascript://x", "ftp://example.com/file", "not a url" })
                {
                    if (auto* editor = etBeginEdit (*v, 0, 2, bad))
                        etKey (*editor, juce::KeyPress::returnKey);

                    expect (! v->linkClick (0, 2), juce::String (bad) + " does not open");
                }

                expectEquals (opened.size(), 1, "nothing but the first was opened");
                auto* tip = dynamic_cast<juce::TooltipClient*> (v->urlMark (0, 2));
                expect (tip != nullptr, "the mark of an invalid URL is a tooltip client");

                if (tip != nullptr)
                    expectEquals (tip->getTooltip(), juce::String ("This might not be a valid URL"));
            }
        }

        beginTest ("scrollButtons: columns wider than the table show two chevrons that scroll by 120 px");
        {
            FmHarness h;
            h.load ("root = Stack([tbl])\n"
                    "tbl = EditableTable(\"w\", [a, b, c], [r])\n"
                    "a = { type: \"text\", key: \"a\", header: \"A\", width: 300 }\n"
                    "b = { type: \"text\", key: \"b\", header: \"B\", width: 300 }\n"
                    "c = { type: \"text\", key: \"c\", header: \"C\", width: 300 }\n"
                    "r = { id: \"1\", values: [\"x\", \"y\", \"z\"] }\n");

            if (auto* v = etView (h.at ("tbl")))
            {
                auto* right = v->scrollButton (true);
                auto* left = v->scrollButton (false);
                expect (right != nullptr && right->isVisible() && left != nullptr && left->isVisible(), "the buttons show on overflow");
                expect (! left->isEnabled(), "nothing to the left at the start");
                right->triggerClick();
                fmPump();
                expectEquals (v->scrollX(), 120);
                left->triggerClick();
                fmPump();
                expectEquals (v->scrollX(), 0);
            }

            FmHarness fit;
            fit.load (etRoster);

            if (auto* v = etView (fit.at ("tbl")))
                expect (! v->scrollButton (true)->isVisible(), "no buttons while the columns fit");
        }

        beginTest ("blurCommitsAndClickOutsideDeselects: moving focus out of the table commits the text and clears the selection");
        {
            FmHarness h (true);
            h.load (etRoster);
            juce::TextEditor elsewhere;
            elsewhere.setBounds (0, 600, 100, 20);
            h.window.addAndMakeVisible (elsewhere);
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                auto* editor = etBeginEdit (*v, 0, 0, "Blurred");
                expect (editor != nullptr && editor->hasKeyboardFocus (false), "the editor has the real focus");
                elsewhere.grabKeyboardFocus();
                fmPump();
                expect (! v->isEditing(), "the edit ended");
                expectEquals (v->cellText (0, 0), juce::String ("Blurred"), "blur commits");
                expect (v->selectedCell() == juce::Point<int> (-1, -1), "the selection is cleared");
            }
        }

        beginTest ("clickOutsideNonFocusable: a real mouse-down on space that takes no focus commits the edit and clears the selection");
        {
            juce::PopupMenu::dismissAllActiveMenus();
            FmHarness h (true);
            h.load (etRoster);
            expect (etOnTop (h.window), "the window is the topmost one, so a click through its peer reaches its components");
            EtHit hit;
            hit.setBounds (0, 600, 200, 30);
            h.window.addAndMakeVisible (hit);
            auto* v = etView (h.at ("tbl"));
            auto* table = dynamic_cast<juce::Component*> (v);

            if (v != nullptr && table != nullptr)
            {
                auto* editor = etBeginEdit (*v, 0, 0, "Outside");
                expect (editor != nullptr && editor->hasKeyboardFocus (false), "the editor has the real focus");

                if (editor != nullptr)
                {
                    etPeerClick (h.window, etCentreIn (h.window, *editor));
                    expect (v->isEditing() && v->cellEditor() == editor, "a mouse-down on the editor keeps the edit");
                    expectEquals (editor->getText(), juce::String ("Outside"), "and its text");
                }

                etPeerClick (h.window, etCentreIn (h.window, hit));
                expectEquals (hit.downs, 1, "the click reached the component through the window's peer");
                expect (! v->isEditing(), "a mouse-down on a component that takes no focus ends the edit");
                expectEquals (v->cellText (0, 0), juce::String ("Outside"), "and commits it");
                expect (v->selectedCell() == juce::Point<int> (-1, -1), "and clears the selection");

                // Empty Panel space below the table.
                const juce::Point<int> empty (300, 400);
                expect (! table->getScreenBounds().contains (h.window.localPointToGlobal (empty)), "the point is outside the table");
                auto* at = h.window.getComponentAt (empty);
                expect (at != nullptr && at != table && ! table->isParentOf (at) && ! at->getWantsKeyboardFocus(),
                        "the point is panel space that takes no focus");
                etBeginEdit (*v, 1, 0, "Panel");
                etPeerClick (h.window, empty);
                expect (! v->isEditing(), "a mouse-down on empty panel space ends the edit");
                expectEquals (v->cellText (1, 0), juce::String ("Panel"), "and commits it");
                expect (v->selectedCell() == juce::Point<int> (-1, -1), "and clears the selection");
            }
            else
            {
                expect (false, "tbl is an EditableTable");
            }
        }

        beginTest ("clickInsideSelectPopup: a mouse-down in a Select cell's open pop-up keeps the edit; one outside it ends it");
        {
            juce::PopupMenu::dismissAllActiveMenus();
            FmHarness h (true);
            h.load (etRoster);
            expect (etOnTop (h.window), "the window is the topmost one, so a click through its peer reaches its components");
            EtHit hit;
            hit.setBounds (0, 600, 200, 30);
            h.window.addAndMakeVisible (hit);
            auto* v = etView (h.at ("tbl"));
            auto* box = v != nullptr ? etBox (dynamic_cast<juce::Component&> (*v)) : nullptr;
            expect (box != nullptr, "the table list is found");

            if (v != nullptr && box != nullptr)
            {
                etClick (*box, 0, 1, 20);
                etClick (*box, 0, 1, 20, false);   // no pumping after it: the OS may dismiss a pop-up when another app is frontmost
                auto* combo = v->cellCombo();
                auto* menu = juce::Component::getCurrentlyModalComponent();
                expect (combo != nullptr && combo->isPopupActive() && menu != nullptr, "the second click opened the pop-up");

                if (combo != nullptr && menu != nullptr)
                {
                    expect (! dynamic_cast<juce::Component&> (*v).isParentOf (menu), "the pop-up is not inside the table");
                    etPeerClick (h.window, etCentreIn (h.window, *menu), false);
                    expect (v->isEditing() && combo->isPopupActive(), "a mouse-down inside the pop-up keeps the edit and the pop-up");
                    etPeerClick (h.window, etCentreIn (h.window, *menu));   // the mouse-up picks the item under it
                    juce::PopupMenu::dismissAllActiveMenus();
                    fmPump();

                    etClick (*box, 0, 1, 20);
                    etClick (*box, 0, 1, 20, false);
                    expect (v->cellCombo() != nullptr && v->cellCombo()->isPopupActive(), "the pop-up is open again");
                    etPeerClick (h.window, etCentreIn (h.window, hit));
                    expect (! v->isEditing(), "a mouse-down outside the table and the pop-up ends the edit");
                    expect (v->selectedCell() == juce::Point<int> (-1, -1), "and clears the selection");
                    etWaitFor ([] { return juce::Component::getNumCurrentlyModalComponents() == 0; });
                    expectEquals (juce::Component::getNumCurrentlyModalComponents(), 0, "and the pop-up is gone");
                }
            }

            juce::PopupMenu::dismissAllActiveMenus();
        }

        beginTest ("linkClickInLaterColumn: a real mouse click on the text of a link in the third column opens it");
        {
            FmHarness h (true);
            h.load (etNumbers);
            auto* v = etView (h.at ("tbl"));
            auto* box = v != nullptr ? etBox (dynamic_cast<juce::Component&> (*v)) : nullptr;
            expect (box != nullptr, "the table list is found");

            if (v != nullptr && box != nullptr)
            {
                juce::StringArray opened;
                v->setUrlLauncher ([&opened] (const juce::String& u) { opened.add (u); });
                etClick (*box, 0, 2, 20);
                expectEquals (opened.joinIntoString ("|"), juce::String ("https://example.com"), "the click on the link text opened it");
                etClick (*box, 0, 2, 4);
                expectEquals (opened.size(), 1, "a click in the padding left of the text does not open it again");
                expect (v->selectedCell() == juce::Point<int> (2, 0), "and selects the cell");
            }
        }

        beginTest ("overlaysInRealPlace: the editor sits on its cell and above the rows, and so do the URL marks, on late rows");
        {
            FmHarness h (true);
            h.load (etTall (8));
            auto* v = etView (h.at ("tbl"));
            auto* box = v != nullptr ? etBox (dynamic_cast<juce::Component&> (*v)) : nullptr;
            expect (box != nullptr, "the table list is found");

            if (v != nullptr && box != nullptr)
            {
                auto* content = box->getViewport()->getViewedComponent();

                for (const int row : { 0, 1, 6 })
                {
                    v->clickCell (row, 0);
                    v->clickCell (row, 0);
                    auto* editor = v->cellEditor();
                    expect (editor != nullptr, "an editor on row " + juce::String (row));

                    if (editor != nullptr)
                    {
                        const auto cell = box->getCellPosition (1, row, true);
                        const auto inTable = box->getLocalArea (editor, editor->getLocalBounds());
                        expect (cell.expanded (2).contains (inTable), "the editor of row " + juce::String (row) + " is on its cell: " + inTable.toString() + " vs " + cell.toString());
                        expect (content->getComponentAt (editor->getBounds().getCentre()) == editor, "the editor of row " + juce::String (row) + " is above the row");
                    }

                    v->pressKey (juce::KeyPress (juce::KeyPress::escapeKey));
                }

                for (const int row : { 0, 5, 7 })
                {
                    auto* mark = v->urlMark (row, 2);
                    expect (mark != nullptr, "a mark on row " + juce::String (row));

                    if (mark != nullptr)
                    {
                        const auto cell = box->getCellPosition (3, row, true);
                        expect (cell.contains (box->getLocalArea (mark, mark->getLocalBounds())), "the mark of row " + juce::String (row) + " is on its cell");
                        expect (content->getComponentAt (mark->getBounds().getCentre()) == mark, "the mark of row " + juce::String (row) + " is above the row");
                    }
                }
            }
        }

        beginTest ("escapeClosesSelectPopup: Escape, delivered to the focused ComboBox and handed up the parents, closes the pop-up and ends the edit");
        {
            juce::PopupMenu::dismissAllActiveMenus();
            FmHarness h (true);
            h.load (etRoster);
            auto* v = etView (h.at ("tbl"));
            auto* box = v != nullptr ? etBox (dynamic_cast<juce::Component&> (*v)) : nullptr;
            expect (box != nullptr, "the table list is found");

            if (v != nullptr && box != nullptr)
            {
                etClick (*box, 0, 1, 20);
                etClick (*box, 0, 1, 20, false);   // no pumping after it: the OS may dismiss a pop-up when another app is frontmost
                auto* combo = v->cellCombo();
                expect (combo != nullptr && combo->isPopupActive(), "the second click opened the pop-up: combo " + juce::String (combo != nullptr ? 1 : 0) + " showing " + juce::String (combo != nullptr && combo->isShowing() ? 1 : 0) + " editing " + juce::String (v->isEditing() ? 1 : 0) + " sel " + juce::String (v->selectedCell().x) + "," + juce::String (v->selectedCell().y) + " modal " + juce::String (juce::Component::getNumCurrentlyModalComponents()) + " winShowing " + juce::String (h.window.isShowing() ? 1 : 0));

                if (combo != nullptr)
                {
                    etEscapeFrom (*combo);   // no pumping first: the pop-up must not merely close by itself later
                    expectEquals (juce::Component::getNumCurrentlyModalComponents(), 0, "Escape closed the pop-up at once");
                    etWaitFor ([&] { return ! v->isEditing(); });
                    expect (! v->isEditing(), "and ended the edit");
                    expectEquals (v->cellText (0, 1), juce::String ("Engineering"), "with the value unchanged");
                }
            }

            FmHarness s (true);
            s.load ("root = Select(\"c\", [SelectItem(\"a\", \"A\")], \"Pick one\")\n");

            if (auto* combo = fmCombo (s.at ("root")))
            {
                combo->showPopup();
                expect (combo->isPopupActive(), "the M3 Select's pop-up is open");
                etEscapeFrom (*combo);
                expectEquals (juce::Component::getNumCurrentlyModalComponents(), 0, "Escape closed it at once");
            }
            else
            {
                expect (false, "the Select has a ComboBox");
            }

            juce::PopupMenu::dismissAllActiveMenus();
        }

        // OPENS A DESKTOP WINDOW (real clicks through its peer). Guards the `datePopover.isOpen()` test in EtTable::clickedSomewhere:
        // a click on the calendar's own blank space reaches the Desktop-wide mouse listener, which would otherwise leave the table.
        beginTest ("dateCellCalendarClicks: a real click on the calendar's blank space keeps the edit and popover; one outside ends both");
        {
            juce::PopupMenu::dismissAllActiveMenus();
            FmHarness h (true);
            h.load (etRoster);
            expect (etOnTop (h.window), "the window is the topmost one, so a click through its peer reaches its components");
            auto* v = etView (h.at ("tbl"));
            auto& host = h.panel.overlay();

            if (v != nullptr)
            {
                v->clickCell (0, 2);
                v->pressKey (juce::KeyPress (juce::KeyPress::returnKey));
                auto* cal = host.popoverContent();
                expect (cal != nullptr && v->isEditing(), "Enter opens the calendar on a date cell");

                if (cal != nullptr)
                {
                    etPeerClick (h.window, h.window.getLocalPoint (cal, juce::Point<int> (3, 3)));
                    expect (host.popoverContent() == cal && v->isEditing(), "a real click on the calendar's padding leaves the popover and the edit alone");
                    etPeerClick (h.window, { 5, 5 });
                    expect (! host.isPopoverShowing() && ! v->isEditing(), "a real click outside closes the popover and ends the edit");
                    expectEquals (v->cellText (0, 2), juce::String ("2024-01-15"), "the cell keeps its date");
                }
            }
            else
            {
                expect (false, "tbl is an EditableTable");
            }
        }
    }
};

static EditableTableInteractionTests editableTableInteractionTests;
