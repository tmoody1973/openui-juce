#include "FormTestHarness.h"
#include "GalleryCatalog.h"

using namespace openui;
using namespace openui::formtest;

// Milestone 4 task 5: Table and Col (reference behaviour report section 10). The reference's own first example is
// apps/gallery/samples/Table.oui; the ticket table with component cells is TableActions.oui.

namespace
{
    render::TableView* tbView (render::RenderedComponent* c)  { return dynamic_cast<render::TableView*> (c); }

    juce::String tbJoin (const juce::StringArray& a)  { return a.joinIntoString ("|"); }

    /** "[a0, a1, ...]" of `count` strings "<prefix><i>", or of the numbers 0..count-1 when `prefix` is empty. */
    juce::String tbList (int count, const juce::String& prefix)
    {
        juce::StringArray items;

        for (int i = 0; i < count; ++i)
            items.add (prefix.isEmpty() ? juce::String (i) : "\"" + prefix + juce::String (i) + "\"");

        return "[" + items.joinIntoString (", ") + "]";
    }

    juce::TableListBox* tbBox (render::TableView& v)  { return dynamic_cast<juce::TableListBox*> (v.tableBox()); }

    double tbContrast (juce::Colour text, juce::Colour ground)  { return fmContrast (text, ground); }

    const char* const tbExample1 =
        "root = Stack([title, tbl])\n"
        "title = TextContent(\"Top Languages\", \"large-heavy\")\n"
        "tbl = Table([Col(\"Language\", langs), Col(\"Users (M)\", users), Col(\"Year\", years)])\n"
        "langs = [\"Python\", \"JavaScript\", \"Java\", \"TypeScript\", \"Go\"]\n"
        "users = [15.7, 14.2, 12.1, 8.5, 5.2]\n"
        "years = [1991, 1995, 1995, 2012, 2009]\n";

    const char* const tbTickets =
        "$editId = 0\n$editTitle = \"\"\n$editPriority = \"\"\n$showEdit = false\n"
        "tickets = {rows: [{id: 1, title: \"Login fails\", priority: \"high\"}, {id: 2, title: \"Typo in footer\", priority: \"low\"},"
        " {id: 3, title: \"Slow export\", priority: \"high\"}]}\n"
        "root = Stack([tbl])\n"
        "tbl = Table([\n"
        "  Col(\"Title\", tickets.rows.title),\n"
        "  Col(\"Priority\", @Each(tickets.rows, \"t\", Tag(t.priority, null, \"sm\", t.priority == \"high\" ? \"danger\" : \"neutral\"))),\n"
        "  Col(\"Edit\", @Each(tickets.rows, \"t\", Button(\"Edit\", Action([@Set($editId, t.id), @Set($editTitle, t.title),"
        " @Set($editPriority, t.priority), @Set($showEdit, true)]), \"secondary\", \"normal\", \"small\")))\n"
        "])\n";
}

struct TableTests : juce::UnitTest
{
    TableTests() : juce::UnitTest ("Table", "render") {}

    void runTest() override
    {
        beginTest ("columnsAndRows: the reference's first example has 3 columns, 5 rows and its header labels in order");
        {
            FmHarness h;
            h.load (tbExample1);
            auto* t = tbView (h.at ("tbl"));
            expect (t != nullptr, "tbl is a Table");

            if (t != nullptr)
            {
                expectEquals (tbJoin (t->headerLabels()), juce::String ("Language|Users (M)|Year"));
                expectEquals (t->rowCount(), 5);
                expectEquals (t->cellText (0, 0), juce::String ("Python"));
                expectEquals (t->cellText (1, 1), juce::String ("14.2"));
                expectEquals (t->cellText (4, 2), juce::String ("2009"));
                expect (! t->pagerVisible(), "5 rows: no pager");
                expectEquals ((int) h.panel.diagnostics().size(), 0);
                expectGreaterThan (h.at ("tbl")->getPreferredHeight (420), 45 * 6, "a header and five rows");
            }
        }

        beginTest ("raggedColumns: lengths 5, 2 and 0 give 5 rows, empty cells in the short columns, and no diagnostic");
        {
            FmHarness h;
            h.load ("root = Table([Col(\"A\", [1, 2, 3, 4, 5]), Col(\"B\", [\"x\", \"y\"]), Col(\"C\", [])])\n");
            auto* t = tbView (h.at ("root"));
            expect (t != nullptr);

            if (t != nullptr)
            {
                expectEquals (t->rowCount(), 5);
                expectEquals (t->cellText (4, 0), juce::String ("5"));
                expectEquals (t->cellText (1, 1), juce::String ("y"));
                expectEquals (t->cellText (2, 1), juce::String(), "past the end of a short column");
                expectEquals (t->cellText (0, 2), juce::String(), "an empty column");
                expectEquals ((int) h.panel.diagnostics().size(), 0);
            }
        }

        beginTest ("pagesOfTen: 25 rows are 3 pages; next moves on by ten; the pager is hidden at 10 rows");
        {
            FmHarness h;
            h.load ("root = Table([Col(\"N\", " + tbList (25, {}) + ")])\n");
            auto* t = tbView (h.at ("root"));
            expect (t != nullptr);

            if (t != nullptr)
            {
                expectEquals (t->rowCount(), 25);
                expectEquals (t->pageCount(), 3);
                expect (t->pagerVisible(), "more than one page: the pager shows");
                expectEquals (t->currentPage(), 0);
                expectEquals (tbBox (*t)->getNumRows(), 10);
                auto* nextButton = dynamic_cast<juce::Button*> (t->pagerButton (true));
                auto* prevButton = dynamic_cast<juce::Button*> (t->pagerButton (false));
                expect (nextButton != nullptr && prevButton != nullptr && nextButton->isVisible() && prevButton->isVisible());
                expect (! prevButton->isEnabled(), "no page before the first");

                nextButton->triggerClick();
                fmPump();
                expectEquals (t->currentPage(), 1);
                expectEquals (tbBox (*t)->getNumRows(), 10);
                nextButton->triggerClick();
                fmPump();
                expectEquals (t->currentPage(), 2);
                expectEquals (tbBox (*t)->getNumRows(), 5, "the last page has the 5 left over");
                expect (! nextButton->isEnabled(), "no page after the last");
                t->setPage (99);
                expectEquals (t->currentPage(), 2, "a page past the end is clamped to the last");
            }
        }

        beginTest ("pageShowsItsRows: only the rows of the visible page hold their live components");
        {
            FmHarness h;
            juce::StringArray names;

            for (int i = 0; i < 25; ++i)
                names.add ("Tag(\"r" + juce::String (i) + "\")");

            h.load ("root = Table([Col(\"T\", [" + names.joinIntoString (", ") + "])])\n");
            auto* t = tbView (h.at ("root"));
            expect (t != nullptr);

            if (t != nullptr)
            {
                expect (t->cellComponent (0, 0) != nullptr && t->cellComponent (9, 0) != nullptr, "rows 0 to 9 on page 1");
                expect (t->cellComponent (10, 0) == nullptr, "row 10 is on the next page");
                t->setPage (1);
                expect (t->cellComponent (0, 0) == nullptr, "row 0 is off the page now");
                expect (t->cellComponent (10, 0) != nullptr && t->cellComponent (19, 0) != nullptr, "rows 10 to 19 on page 2");
                expect (t->cellComponent (20, 0) == nullptr);
            }
        }

        beginTest ("pagerHiddenAtTen: exactly 10 rows is one page, 11 is two");
        {
            for (const auto [rows, pager] : { std::pair { 10, false }, std::pair { 11, true } })
            {
                FmHarness h;
                h.load ("root = Table([Col(\"N\", " + tbList (rows, {}) + ")])\n");
                auto* t = tbView (h.at ("root"));
                expect (t != nullptr && t->pagerVisible() == pager, juce::String (rows) + " rows");
            }
        }

        beginTest ("scalarDataIsOneRow: a Col whose data is not a list has a single cell");
        {
            FmHarness h;
            h.load ("root = Table([Col(\"Word\", \"solo\"), Col(\"N\", 42)])\n");
            auto* t = tbView (h.at ("root"));
            expect (t != nullptr);

            if (t != nullptr)
            {
                expectEquals (t->rowCount(), 1);
                expectEquals (t->cellText (0, 0), juce::String ("solo"));
                expectEquals (t->cellText (0, 1), juce::String ("42"));
            }
        }

        beginTest ("colTypeIsIgnored: \"action\" and \"number\" change nothing");
        {
            FmHarness h;
            h.load ("root = Table([Col(\"A\", [1, 2], \"action\"), Col(\"B\", [3, 4], \"number\")])\n");
            auto* t = tbView (h.at ("root"));
            expect (t != nullptr && t->rowCount() == 2 && t->cellText (1, 1) == "4");
            expectEquals ((int) h.panel.diagnostics().size(), 0);
        }

        beginTest ("noColumnsRendersNothing: no Col, no height");
        {
            FmHarness h;
            h.load ("root = Table([])\n");
            auto* t = h.at ("root");
            expect (t != nullptr, "the Table exists");

            if (t != nullptr)
                expectEquals (t->getPreferredHeight (420), 0);
        }

        beginTest ("mixedData: plain values and components keep their own rows");
        {
            FmHarness h;
            h.load ("root = Table([Col(\"M\", [\"a\", t1, \"c\", t2])])\nt1 = Tag(\"one\")\nt2 = Tag(\"two\")\n");
            auto* t = tbView (h.at ("root"));
            expect (t != nullptr);

            if (t != nullptr)
            {
                expectEquals (t->rowCount(), 4);
                expectEquals (t->cellText (0, 0), juce::String ("a"));
                expectEquals (t->cellText (2, 0), juce::String ("c"));
                expectEquals (t->cellText (1, 0), juce::String(), "a component cell has no text");
                expect (t->cellComponent (0, 0) == nullptr && t->cellComponent (2, 0) == nullptr, "plain cells hold no component");
                expect (t->cellComponent (1, 0) == h.at ("t1"), "row 1 is t1, the live Tag");
                expect (t->cellComponent (3, 0) == h.at ("t2"), "row 3 is t2, the live Tag");
            }
        }

        beginTest ("duplicateReference: a second use of a named cell leaves its row empty and does not shift the rows after it");
        {
            FmHarness h;
            h.load ("root = Table([Col(\"S\", [a, a, b])])\na = Tag(\"ok\")\nb = Tag(\"bad\")\n");
            auto* t = tbView (h.at ("root"));
            expect (t != nullptr);

            if (t != nullptr)
            {
                expectEquals (t->rowCount(), 3);
                expect (t->cellComponent (0, 0) == h.at ("a"), "row 0 is a");
                expect (t->cellComponent (1, 0) == nullptr, "row 1 (the second reference) shows no component, above all not b");
                expect (t->cellComponent (2, 0) == h.at ("b"), "row 2 is b");
            }
        }

        beginTest ("nestedList: a list inside data is one text cell, never flattened into component rows");
        {
            FmHarness h;
            h.load ("root = Table([Col(\"X\", [[t1], t2])])\nt1 = Tag(\"inner\")\nt2 = Tag(\"outer\")\n");
            auto* t = tbView (h.at ("root"));
            expect (t != nullptr);

            if (t != nullptr)
            {
                expectEquals (t->rowCount(), 2);
                expect (t->cellComponent (0, 0) == nullptr, "the nested list holds no live component");
                expect (h.at ("t1") == nullptr, "the Tag inside the nested list is not mounted");
                expect (t->cellComponent (1, 0) == h.at ("t2") && h.at ("t2") != nullptr, "row 1 is t2");
            }
        }

        beginTest ("buttonOnStripe: a secondary Button's border shows on the striped row as on the plain rows, light and dark looks (TableActions)");
        {
            // Task 6p: on row 2 of TableActions the Edit button's border was the look's opaque outline (0xffdddddd) and the
            // stripe under it composed to 0xffdcdcdc, so the border vanished. The fill is transparent on every row (the
            // reference's secondary button), so what is measured is the border against the pixel just inside it.
            juce::String program;

            for (const auto& s : gallery::componentSamples())
                if (s.title == "TableActions")
                    program = s.chunks.front();

            expect (program.isNotEmpty(), "the TableActions sample exists");
            juce::LookAndFeel_V4 dark (juce::LookAndFeel_V4::getDarkColourScheme());

            for (auto* look : { (juce::LookAndFeel*) nullptr, (juce::LookAndFeel*) &dark })
            {
                const juce::String which = look == nullptr ? "light look" : "dark look";
                FmHarness h;

                if (look != nullptr)
                    h.panel.setLookAndFeel (look);

                h.panel.setSize (480, 900);
                h.panel.setVisible (true);
                h.load (program);
                const auto image = h.panel.createComponentSnapshot (h.panel.getLocalBounds(), true, 1.0f);
                std::vector<juce::Component*> edits;
                std::function<void (juce::Component*)> collect = [&] (juce::Component* c)
                {
                    if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->getButtonText() == "Edit")
                        edits.push_back (b);

                    for (auto* child : c->getChildren())
                        collect (child);
                };
                collect (&h.panel);
                expectEquals ((int) edits.size(), 3);
                std::vector<double> ratios;

                for (auto* b : edits)
                {
                    const auto r = h.panel.getLocalArea (b, b->getLocalBounds());
                    const auto border = image.getPixelAt (r.getX(), r.getCentreY());
                    const auto inside = image.getPixelAt (r.getX() + 4, r.getCentreY());
                    const auto beside = image.getPixelAt (r.getX() - 3, r.getCentreY());
                    ratios.push_back (fmContrast (border, inside));
                    logMessage (which + ": Edit at y " + juce::String (r.getY()) + ": border " + border.toDisplayString (false) + " inside "
                                + inside.toDisplayString (false) + " beside " + beside.toDisplayString (false) + " -> "
                                + juce::String (ratios.back(), 3) + ":1");
                    expect (inside == beside, which + ": the resting fill is the row's own ground (transparent), on every row");
                }

                // Row 2's border must show (1.1:1) and be no fainter than the look's opaque outline would be on that stripe. Not
                // "as many :1 as rows 1 and 3": in the dark look the stripe lightens the ground toward the light border, so the
                // ratio falls (5.02 to 4.24:1) while the line stays plainly visible.
                if (ratios.size() == 3)
                {
                    const auto stripe = image.getPixelAt (h.panel.getLocalArea (edits[1], edits[1]->getLocalBounds()).getX() + 4,
                                                          h.panel.getLocalArea (edits[1], edits[1]->getLocalBounds()).getCentreY());
                    const auto opaque = fmContrast (h.panel.findColour (juce::GroupComponent::outlineColourId), stripe);
                    expect (ratios[1] >= 1.1, which + ": row 2's border shows against the stripe: " + juce::String (ratios[1], 3) + ":1");
                    expect (ratios[1] >= opaque - 0.005, which + ": row 2's border is no fainter than the opaque outline there ("
                                                             + juce::String (opaque, 3) + ":1): " + juce::String (ratios[1], 3) + ":1");
                    logMessage (which + ": the opaque outline on the stripe would be " + juce::String (opaque, 3) + ":1");
                }

                h.panel.setLookAndFeel (nullptr);   // before `dark` goes
            }
        }

        beginTest ("textContrast: body and header text are at least 4.5:1 against the stripe and the plain row");
        {
            FmHarness h;
            h.load (tbExample1);
            auto* t = tbView (h.at ("tbl"));
            expect (t != nullptr);

            if (t != nullptr)
            {
                // The Panel paints its look's window colour (Task 5b), so a plain row is that colour. The stripe is translucent,
                // so it is laid over that.
                const auto plain = h.panel.findColour (juce::ResizableWindow::backgroundColourId);
                const auto stripe = plain.overlaidWith (t->stripeColour());
                const auto body = t->bodyTextColour(), header = t->headerTextColour();
                const auto check = [this] (const juce::String& what, juce::Colour text, juce::Colour ground)
                {
                    const auto ratio = tbContrast (text, ground);
                    logMessage (what + ": " + juce::String (ratio, 2) + ":1");
                    expect (ratio >= 4.5, what + " is " + juce::String (ratio, 2) + ":1, under 4.5:1");
                };

                check ("body text on the plain row", body, plain);
                check ("body text on the stripe", body, stripe);
                check ("header text on the plain row", header, plain);
            }
        }

        beginTest ("pagedText: page 2 shows row 10 first, and a shrinking table clamps the page");
        {
            FmHarness h;
            h.load ("root = Table([Col(\"N\", n)])\nn = " + tbList (25, {}) + "\n");
            auto* t = tbView (h.at ("root"));
            expect (t != nullptr);

            if (t != nullptr)
            {
                expectEquals (t->visibleCellText (0, 0), juce::String ("0"));
                t->setPage (1);
                expectEquals (t->visibleCellText (0, 0), juce::String ("10"), "the first row of page 2");
                expectEquals (t->visibleCellText (9, 0), juce::String ("19"));
                t->setPage (2);
                expectEquals (t->visibleCellText (4, 0), juce::String ("24"));
                h.patch ("n = " + tbList (12, {}) + "\n");
                expectEquals (t->pageCount(), 2);
                expectEquals (t->currentPage(), 1, "page 3 no longer exists: the last page");
                expectEquals (t->visibleCellText (1, 0), juce::String ("11"));
                h.patch ("n = " + tbList (5, {}) + "\n");
                expectEquals (t->currentPage(), 0);
                expect (! t->pagerVisible());
            }
        }

        beginTest ("componentCellsAreLive: the Edit button of the second ticket runs its action, and no cell is rebuilt");
        {
            FmHarness h (true);
            h.load (tbTickets);
            auto* t = tbView (h.at ("tbl"));
            expect (t != nullptr);

            if (t != nullptr)
            {
                expectEquals (t->rowCount(), 3);
                expectEquals (t->cellText (1, 0), juce::String ("Typo in footer"));
                auto* edit = t->cellComponent (1, 2);
                auto* tag = t->cellComponent (0, 1);
                expect (edit != nullptr && tag != nullptr, "the Button and Tag cells are mounted in the table");
                expect (edit != nullptr && fmFind<juce::Button> (edit) != nullptr, "the Edit cell holds a button");

                fmClick (h, edit);
                expectEquals ((int) h.state ("$editId"), 2);
                expectEquals (h.state ("$editTitle").toString(), juce::String ("Typo in footer"));
                expectEquals (h.state ("$editPriority").toString(), juce::String ("low"));
                expect ((bool) h.state ("$showEdit"));

                h.patch ("$showEdit = false\n");
                expect (t->cellComponent (1, 2) == edit && t->cellComponent (0, 1) == tag, "same components after a re-parse");
            }
        }

        beginTest ("componentCellsFollowTheHeaderAtOnce: right after a resize, with no message-loop turn, each cell sits under its column");
        {
            FmHarness h;
            h.load (tbTickets);
            auto* t = tbView (h.at ("tbl"));
            expect (t != nullptr);

            if (t != nullptr)
            {
                auto* box = tbBox (*t);
                const auto misplaced = [&]
                {
                    int bad = 0, checked = 0;

                    for (int row = 0; row < t->rowCount(); ++row)
                        for (int col = 1; col <= 2; ++col)   // the Tag and Button columns
                            if (auto* cell = t->cellComponent (row, col))
                            {
                                ++checked;
                                bad += box->getLocalPoint (cell->getParentComponent(), juce::Point<int>()).x
                                               == box->getHeader().getColumnPosition (col).getX() ? 0 : 1;
                            }

                    expectGreaterThan (checked, 0, "there are component cells to check");
                    return bad;
                };

                for (const auto width : { 300, 520, 410 })
                {
                    h.panel.setSize (width, 640);   // no pump, no flush: what a person sees on the very next paint
                    expectEquals (misplaced(), 0, "cells under their columns at width " + juce::String (width));
                }
            }
        }

        beginTest ("tenThousandRows: a 10,000-row table updates and paints its visible page in under 500 ms");
        {
            FmHarness h;
            const auto program = "root = Table([Col(\"A\", " + tbList (10000, {}) + "), Col(\"B\", " + tbList (10000, "row ") + ")])\n";
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            h.load (program);
            auto* root = h.at ("root");
            const auto t1 = juce::Time::getMillisecondCounterHiRes();
            auto* t = tbView (root);
            expect (t != nullptr);

            if (t != nullptr)
            {
                root->setSize (420, root->getPreferredHeight (420));
                const auto image = root->createComponentSnapshot (root->getLocalBounds());
                const auto t2 = juce::Time::getMillisecondCounterHiRes();
                const auto elapsed = t2 - t0;
                logMessage ("tenThousandRows: update " + juce::String (t1 - t0, 1) + " ms, paint " + juce::String (t2 - t1, 1)
                            + " ms, total " + juce::String (elapsed, 1) + " ms");
                expectEquals (t->rowCount(), 10000);
                expectEquals (t->pageCount(), 1000);
                expect (image.isValid());
                expect (elapsed < 500.0, "under 500 ms in Debug");
                t->setPage (999);
                expectEquals (tbBox (*t)->getNumRows(), 10);
                expectEquals (t->cellText (9999, 1), juce::String ("row 9999"));
            }
        }
    }
};

static TableTests tableTests;
