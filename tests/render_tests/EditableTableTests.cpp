#include "EditableTableTestHelpers.h"

using namespace openui;
using namespace openui::formtest;
using namespace openui::ettest;

// Milestone 4 task 6: EditableTable (reference behaviour report section 11). The reference's own example 6 is
// apps/gallery/samples/EditableTable.oui. Edits stay in the table until Save Changes writes `[{id, values[]}]` to the form
// field named by the table and fires "Save Changes".

struct EditableTableTests : juce::UnitTest
{
    EditableTableTests() : juce::UnitTest ("EditableTable", "render") {}

    void runTest() override
    {
        beginTest ("structure: headers, rows, positional values, a Select cell shows its option's label, no changes bar");
        {
            FmHarness h;
            h.load (etRoster);
            auto* v = etView (h.at ("tbl"));
            expect (v != nullptr, "tbl is an EditableTable");

            if (v != nullptr)
            {
                expectEquals (v->headerLabels().joinIntoString ("|"), juce::String ("Name|Role|Start Date"));
                expectEquals (v->rowCount(), 2);
                expectEquals (v->cellText (0, 0), juce::String ("Alex Kim"));
                expectEquals (v->cellText (0, 1), juce::String ("Engineering"));
                expectEquals (v->cellText (1, 2), juce::String ("2024-03-02"));
                expectEquals (v->changesText(), juce::String(), "no changes, no bar");
                expectEquals ((int) h.panel.diagnostics().size(), 0);
            }
        }

        beginTest ("selection: the first click selects, the second edits; arrows move the selection");
        {
            FmHarness h;
            h.load (etRoster);
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                v->clickCell (1, 0);
                expect (v->selectedCell() == juce::Point<int> (0, 1), "selected (column 0, row 1)");
                expect (! v->isEditing(), "one click only selects");
                expect (v->pressKey (juce::KeyPress (juce::KeyPress::rightKey)));
                expect (v->selectedCell() == juce::Point<int> (1, 1), "right");
                v->pressKey (juce::KeyPress (juce::KeyPress::upKey));
                expect (v->selectedCell() == juce::Point<int> (1, 0), "up");
                v->pressKey (juce::KeyPress (juce::KeyPress::leftKey));
                v->pressKey (juce::KeyPress (juce::KeyPress::leftKey));
                expect (v->selectedCell() == juce::Point<int> (0, 0), "left stops at the first column");
                v->clickCell (0, 0);
                expect (v->isEditing() && v->cellEditor() != nullptr, "a second click on the selected cell edits");
            }
        }

        beginTest ("keysThatEdit: Enter and F2 start an edit; a printable key replaces the content");
        {
            FmHarness h;
            h.load (etRoster);
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                v->clickCell (0, 0);
                v->pressKey (juce::KeyPress (juce::KeyPress::returnKey));
                expect (v->isEditing(), "Enter edits");
                expectEquals (v->cellEditor()->getText(), juce::String ("Alex Kim"), "the editor starts with the cell's text");
                etKey (*v->cellEditor(), juce::KeyPress::escapeKey);
                expect (! v->isEditing());
                v->pressKey (juce::KeyPress (juce::KeyPress::F2Key));
                expect (v->isEditing(), "F2 edits");
                etKey (*v->cellEditor(), juce::KeyPress::escapeKey);
                v->pressKey (juce::KeyPress ('Z', 0, 'Z'));
                expect (v->isEditing(), "a printable key edits");
                expectEquals (v->cellEditor()->getText(), juce::String ("Z"), "and replaces the content");
            }
        }

        beginTest ("editAndSaveWritesRows: Save writes [{id, values[]}] to the field `roster` and fires one \"Save Changes\"");
        {
            FmHarness h;
            h.load (etRoster);
            auto* v = etView (h.at ("tbl"));
            expect (v != nullptr);

            if (v != nullptr)
            {
                auto* editor = etBeginEdit (*v, 0, 0, "Alex K");
                expect (editor != nullptr, "the editor opened");

                if (editor != nullptr)
                    etKey (*editor, juce::KeyPress::returnKey);

                expectEquals (v->cellText (0, 0), juce::String ("Alex K"));
                expectEquals (v->changesText(), juce::String ("1 changes made"));
                expect (etStored (h).isVoid(), "nothing is written before Save");
                expect (v->saveButton() != nullptr && v->saveButton()->isVisible());
                v->saveButton()->triggerClick();
                fmPump();
                h.panel.flushForTesting();

                const auto rows = etStored (h);
                expect (rows.isArray() && rows.size() == 2, "two rows are stored: " + juce::JSON::toString (rows, true));

                if (rows.size() == 2)
                {
                    expectEquals (rows[0]["id"].toString(), juce::String ("1"));
                    expectEquals (rows[0]["values"][0].toString(), juce::String ("Alex K"));
                    expectEquals (rows[0]["values"][1].toString(), juce::String ("eng"));
                    expectEquals (rows[0]["values"][2].toString(), juce::String ("2024-01-15"));
                    expectEquals (rows[1]["id"].toString(), juce::String ("2"));
                    expectEquals (rows[1]["values"][0].toString(), juce::String ("Jamie Lee"));
                }

                expectEquals (etCount (h.events, "Save Changes"), 1, "one Save Changes event");
                expectEquals (v->changedCells(), 0, "the baseline is the saved rows");
                expectEquals (v->changesText(), juce::String(), "the bar is gone");
            }
        }

        beginTest ("noWriteBeforeSave: edits alone leave the field unset and fire nothing");
        {
            FmHarness h;
            h.load (etRoster);
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                if (auto* editor = etBeginEdit (*v, 1, 0, "Jamie L"))
                    etKey (*editor, juce::KeyPress::returnKey);

                fmPump();
                h.panel.flushForTesting();
                expect (etStored (h).isVoid(), "the field is unset");
                expectEquals ((int) h.events.size(), 0);
                expectEquals (v->changedCells(), 1);
            }
        }

        beginTest ("numberNaNIsZero: a number cell parses like parseFloat and NaN becomes 0");
        {
            FmHarness h;
            h.load (etNumbers);
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                expectEquals (v->cellText (0, 1), juce::String ("30"));

                if (auto* editor = etBeginEdit (*v, 0, 1, "abc"))
                    etKey (*editor, juce::KeyPress::returnKey);

                expectEquals (v->cellText (0, 1), juce::String ("0"), "abc is NaN, so 0");
                expectEquals (v->changedCells(), 1);

                if (auto* editor = etBeginEdit (*v, 0, 1, "12.5"))
                    etKey (*editor, juce::KeyPress::returnKey);

                expectEquals (v->cellText (0, 1), juce::String ("12.5"));
            }
        }

        beginTest ("urlWarning: a URL cell that is not a valid URL shows the warning mark");
        {
            FmHarness h;
            h.load (etNumbers);
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                expect (! v->urlWarning (0, 2), "https://example.com is valid");

                if (auto* editor = etBeginEdit (*v, 0, 2, "not a url"))
                    etKey (*editor, juce::KeyPress::returnKey);

                expect (v->urlWarning (0, 2), "\"not a url\" is flagged");
                expect (! v->urlWarning (0, 0), "a text cell never is");
            }
        }

        beginTest ("escapeCancels: Escape leaves the cell as it was");
        {
            FmHarness h;
            h.load (etRoster);
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                if (auto* editor = etBeginEdit (*v, 0, 0, "ZZZ"))
                    etKey (*editor, juce::KeyPress::escapeKey);

                expect (! v->isEditing(), "the edit ended");
                expectEquals (v->cellText (0, 0), juce::String ("Alex Kim"));
                expectEquals (v->changedCells(), 0);
                expect (v->selectedCell() == juce::Point<int> (0, 0), "the cell is still selected");
            }
        }

        beginTest ("tabMovesRight: Tab saves the cell and selects the next one; Shift-Tab goes back");
        {
            FmHarness h;
            h.load (etRoster);
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                if (auto* editor = etBeginEdit (*v, 0, 0, "B"))
                    etKey (*editor, juce::KeyPress::tabKey);

                expectEquals (v->cellText (0, 0), juce::String ("B"));
                expect (v->selectedCell() == juce::Point<int> (1, 0), "moved right");
                v->clickCell (0, 2);
                v->clickCell (0, 2);

                if (auto* editor = v->cellEditor())
                    etKey (*editor, juce::KeyPress::tabKey, juce::ModifierKeys::shiftModifier);

                expect (v->selectedCell() == juce::Point<int> (1, 0), "Shift-Tab moved left from column 2");
            }
        }

        beginTest ("enterMovesDown: Enter saves the cell and selects the one below");
        {
            FmHarness h;
            h.load (etRoster);
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                if (auto* editor = etBeginEdit (*v, 0, 0, "Alex K"))
                    etKey (*editor, juce::KeyPress::returnKey);

                expect (v->selectedCell() == juce::Point<int> (0, 1), "moved down");
                expect (! v->isEditing());

                if (auto* editor = etBeginEdit (*v, 1, 0, "Jamie L"))
                    etKey (*editor, juce::KeyPress::returnKey);

                expect (v->selectedCell() == juce::Point<int> (0, 1), "the last row stays put");
            }
        }

        beginTest ("selectCellSaves: choosing an option saves at once; the option's value is what is stored");
        {
            FmHarness h;
            h.load (etRoster);
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                v->clickCell (0, 1);
                v->clickCell (0, 1);
                auto* combo = v->cellCombo();
                expect (combo != nullptr && combo->isVisible(), "the options show for a Select cell");

                if (combo != nullptr)
                {
                    expectEquals (combo->getNumItems(), 2);
                    combo->setSelectedId (2);   // ComboBox sends the change a message later
                }

                fmPump();

                expectEquals (v->cellText (0, 1), juce::String ("Design"));
                expectEquals (v->changedCells(), 1);
                expect (! v->isEditing(), "choosing ended the edit");
                v->saveButton()->triggerClick();
                fmPump();
                h.panel.flushForTesting();
                expectEquals (etStored (h)[0]["values"][1].toString(), juce::String ("design"));
            }
        }

        beginTest ("changesBarCountsCells: two changed cells read \"2 changes made\"; changing one back counts one");
        {
            FmHarness h;
            h.load (etRoster);
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                if (auto* editor = etBeginEdit (*v, 0, 0, "X"))
                    etKey (*editor, juce::KeyPress::returnKey);

                if (auto* editor = etBeginEdit (*v, 1, 2, "2025-01-01"))
                    etKey (*editor, juce::KeyPress::returnKey);

                expectEquals (v->changesText(), juce::String ("2 changes made"));

                if (auto* editor = etBeginEdit (*v, 0, 0, "Alex Kim"))
                    etKey (*editor, juce::KeyPress::returnKey);

                expectEquals (v->changesText(), juce::String ("1 changes made"), "back to the baseline value: not a change");
            }
        }

        beginTest ("resetRestoresBaseline: Reset puts every cell back and hides the bar");
        {
            FmHarness h;
            h.load (etRoster);
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                if (auto* editor = etBeginEdit (*v, 0, 0, "X"))
                    etKey (*editor, juce::KeyPress::returnKey);

                if (auto* editor = etBeginEdit (*v, 1, 0, "Y"))
                    etKey (*editor, juce::KeyPress::returnKey);

                expectEquals (v->changedCells(), 2);
                v->resetButton()->triggerClick();
                fmPump();
                expectEquals (v->cellText (0, 0), juce::String ("Alex Kim"));
                expectEquals (v->cellText (1, 0), juce::String ("Jamie Lee"));
                expectEquals (v->changedCells(), 0);
                expectEquals (v->changesText(), juce::String());
                expect (etStored (h).isVoid(), "Reset writes nothing");
            }
        }

        beginTest ("headerIcons: Link, CalendarDays, List and Type are in the bundled set and name the column types");
        {
            for (const auto* icon : { "link", "calendar-days", "list", "type" })
                expect (render::IconSet::find (icon) != nullptr, juce::String (icon) + " is in the icon set");

            FmHarness h;
            h.load (etRoster);

            if (auto* v = etView (h.at ("tbl")))
            {
                expectEquals (v->headerIconName (0), juce::String ("type"));
                expectEquals (v->headerIconName (1), juce::String ("list"));
                expectEquals (v->headerIconName (2), juce::String ("calendar-days"));
            }

            FmHarness u;
            u.load (etNumbers);

            if (auto* v = etView (u.at ("tbl")))
                expectEquals (v->headerIconName (2), juce::String ("link"));
        }

        beginTest ("editedCellWithoutValueSurvivesReparse: a cell the data has no value for keeps what was typed");
        {
            FmHarness h;
            const juce::String program = "root = Stack([tbl])\n"
                                         "tbl = EditableTable(\"short\", [cA, cB, cC], [r1])\n"
                                         "cA = { type: \"text\", key: \"a\", header: \"A\" }\n"
                                         "cB = { type: \"text\", key: \"b\", header: \"B\" }\n"
                                         "cC = { type: \"text\", key: \"c\", header: \"C\" }\n";
            h.load (program + "r1 = { id: \"1\", values: [\"x\"] }\n");
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                if (auto* editor = etBeginEdit (*v, 0, 2, "typed"))
                    etKey (*editor, juce::KeyPress::returnKey);

                expectEquals (v->cellText (0, 2), juce::String ("typed"));
                h.patch ("r1 = { id: \"1\", values: [\"x2\"] }\n");
                expectEquals (etView (h.at ("tbl"))->cellText (0, 2), juce::String ("typed"), "the edit survives a re-parse");
                expectEquals (etView (h.at ("tbl"))->changedCells(), 1);
                h.patch ("r1 = { id: \"1\", values: [\"y\", \"z\"] }\n");
                expectEquals (etView (h.at ("tbl"))->cellText (0, 2), juce::String ("typed"), "and a re-parse that brings more values");
                expectEquals (etView (h.at ("tbl"))->cellText (0, 1), juce::String ("z"), "while the other cells follow the data");
            }
        }

        beginTest ("resetClearsHeldSave: a Save held while the statement is open is dropped by Reset");
        {
            FmHarness h;
            h.panel.push (juce::String ("root = Stack([tbl])\n"
                                        "colName = { type: \"text\", key: \"name\", header: \"Name\" }\n"
                                        "row1 = { id: \"1\", values: [\"Alex Kim\"] }\n"
                                        "tbl = EditableTable(\"roster\", [colName], [row1]"));
            h.panel.flushForTesting();
            auto* v = etView (h.at ("tbl"));

            if (v != nullptr)
            {
                if (auto* editor = etBeginEdit (*v, 0, 0, "Alex K"))
                    etKey (*editor, juce::KeyPress::returnKey);

                v->saveButton()->triggerClick();
                fmPump();
                v->resetButton()->triggerClick();
                fmPump();
                h.panel.push (")\n");
                h.panel.end();
                h.panel.flushForTesting();
                h.panel.flushForTesting();
                fmPump();
                expect (etStored (h).isVoid(), "the held Save did not write after Reset");
                expectEquals (etCount (h.events, "Save Changes"), 0, "and fired nothing");
                expectEquals (etView (h.at ("tbl"))->cellText (0, 0), juce::String ("Alex Kim"));
            }
        }

        beginTest ("editWhileStatementOpen: the edit is kept; Save is held until the statement closes");
        {
            FmHarness h;
            h.panel.push (juce::String ("root = Stack([tbl])\n"
                                        "colName = { type: \"text\", key: \"name\", header: \"Name\" }\n"
                                        "row1 = { id: \"1\", values: [\"Alex Kim\"] }\n"
                                        "tbl = EditableTable(\"roster\", [colName], [row1]"));
            h.panel.flushForTesting();
            auto* v = etView (h.at ("tbl"));
            expect (v != nullptr, "the half-written table is mounted");

            if (v != nullptr)
            {
                if (auto* editor = etBeginEdit (*v, 0, 0, "Alex K"))
                    etKey (*editor, juce::KeyPress::returnKey);

                expectEquals (v->cellText (0, 0), juce::String ("Alex K"), "the edit is kept");
                expect (v->saveButton() != nullptr && v->saveButton()->isVisible(), "the bar shows");

                if (v->saveButton() != nullptr)
                    v->saveButton()->triggerClick();

                fmPump();
                h.panel.flushForTesting();
                expect (etStored (h).isVoid(), "nothing is written while the statement is open");
                expectEquals (etCount (h.events, "Save Changes"), 0, "and no event fires");

                h.panel.push (")\n");
                h.panel.end();
                h.panel.flushForTesting();
                h.panel.flushForTesting();
                fmPump();
                h.panel.flushForTesting();
                expectEquals (etStored (h)[0]["values"][0].toString(), juce::String ("Alex K"), "the held Save was written once the statement closed");
                expectEquals (etStored (h)[0]["values"].size(), 1);
                expectEquals (etCount (h.events, "Save Changes"), 1);
                expectEquals (etView (h.at ("tbl"))->cellText (0, 0), juce::String ("Alex K"));
            }
        }
    }
};

static EditableTableTests editableTableTests;
