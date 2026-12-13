#include "FormTestHarness.h"

#include <atomic>

using namespace openui;
using namespace openui::formtest;

// Milestone 4: a container keeps its own state through re-parses (design 6.6, R10), the way StillnessTests.cpp holds
// for a form. One case per container as the tasks add them; task 5 adds the Table's page.

struct ContainerStillnessTests : juce::UnitTest
{
    ContainerStillnessTests() : juce::UnitTest ("Container stillness", "render") {}

    void runTest() override
    {
        beginTest ("tablePageSurvives1000Reparses: the selected page and the Table itself stay put");
        {
            FmHarness h;
            juce::StringArray rows;

            for (int i = 0; i < 25; ++i)
                rows.add (juce::String (i));

            h.load ("root = Stack([tbl])\n"
                    "tbl = Table([Col(\"N\", n)])\n"
                    "n = [" + rows.joinIntoString (", ") + "]\n"
                    "note = \"x\"\n");

            auto* table = h.at ("tbl");
            auto* view = dynamic_cast<render::TableView*> (table);
            expect (view != nullptr, "tbl is a Table");

            if (view == nullptr)
                return;

            view->setPage (2);
            expectEquals (view->currentPage(), 2, "selected the last of three pages (shown as 3 / 3)");
            int moved = 0, rebuilt = 0, builds = h.panel.reconciler().builds();
            juce::String text = "x";

            for (int i = 0; i < 1000; ++i)
            {
                text << "x";   // one character longer on every re-parse: only the trailing statement changes (it is not on screen,
                           // so the cost measured is the re-parse, not text layout)
                h.patch ("note = \"" + text + "\"\n");
                moved += view->currentPage() == 2 ? 0 : 1;
                rebuilt += h.at ("tbl") == table ? 0 : 1;
            }

            expectEquals (moved, 0, "the page never left 2 (0-based)");
            expectEquals (rebuilt, 0, "the Table was never replaced");
            expectEquals (h.panel.reconciler().builds(), builds, "no component was built by any re-parse");
            expectEquals (view->rowCount(), 25);
            expectEquals (view->pageCount(), 3);

            // A re-parse that DOES reach the Table: a value it reads changes on every pass, the row count does not.
            const auto updates = h.panel.reconciler().updates();
            moved = rebuilt = 0;

            for (int i = 0; i < 1000; ++i)
            {
                auto changed = rows;
                changed.set (0, juce::String (1000 + i));
                h.patch ("n = [" + changed.joinIntoString (", ") + "]\n");
                moved += view->currentPage() == 2 ? 0 : 1;
                rebuilt += h.at ("tbl") == table ? 0 : 1;
            }

            expectEquals (moved, 0, "the page stayed 2 through 1,000 updates of the Table's data");
            expectEquals (rebuilt, 0, "the Table was never replaced");
            expectGreaterThan (h.panel.reconciler().updates(), updates, "the Table really was updated");
            expectEquals (view->cellText (0, 0), juce::String ("1999"), "the last value reached it");
            expectEquals (view->rowCount(), 25);
        }

        beginTest ("typedCellSurvives1000Reparses: a cell mid-edit keeps its text, its caret and its editor");
        {
            FmHarness h;
            const juce::String head ("root = Stack([tbl, note])\n"
                                     "tbl = EditableTable(\"roster\", [colName, colRole], [row1, row2])\n"
                                     "colName = { type: \"text\", key: \"name\", header: \"Name\" }\n"
                                     "colRole = { type: \"text\", key: \"role\", header: \"Role\" }\n"
                                     "row1 = { id: \"1\", values: [\"Alex\", \"eng\"] }\n");
            h.load (head + "row2 = { id: \"2\", values: [\"Jamie\", \"design\"] }\nnote = \"x\"\n");
            auto* table = h.at ("tbl");
            auto* view = dynamic_cast<render::EditableTableView*> (table);
            expect (view != nullptr, "tbl is an EditableTable");

            if (view == nullptr)
                return;

            view->clickCell (0, 0);
            view->clickCell (0, 0);
            auto* editor = view->cellEditor();
            expect (editor != nullptr, "the cell is being edited");

            if (editor == nullptr)
                return;

            editor->setText ("Al", false);
            editor->setCaretPosition (2);
            int changedText = 0, movedCaret = 0, replaced = 0, stoppedEditing = 0;
            const auto updates = h.panel.reconciler().updates();
            const auto builds = h.panel.reconciler().builds();

            for (int i = 0; i < 1000; ++i)
            {
                // Row 2 changes on every pass, so the table is really updated (row 1, the edited one, never changes).
                h.patch ("row2 = { id: \"2\", values: [\"Jamie" + juce::String (i) + "\", \"design\"] }\n");
                changedText += editor->getText() == "Al" ? 0 : 1;
                movedCaret += editor->getCaretPosition() == 2 ? 0 : 1;
                replaced += (h.at ("tbl") == table && view->cellEditor() == editor) ? 0 : 1;
                stoppedEditing += view->isEditing() ? 0 : 1;
            }

            expectEquals (changedText, 0, "the editor text was \"Al\" after every re-parse");
            expectEquals (movedCaret, 0, "the caret stayed at 2");
            expectEquals (replaced, 0, "neither the table nor its editor was replaced");
            expectEquals (stoppedEditing, 0, "the cell stayed in edit mode");
            expectEquals (h.panel.reconciler().builds(), builds, "no component was built by any re-parse");
            expectGreaterThan (h.panel.reconciler().updates(), updates, "the table really was updated");
            expectEquals (view->cellText (1, 0), juce::String ("Jamie999"), "the last value reached the table");
            expectEquals (view->cellText (0, 0), juce::String ("Alex"), "the edited cell holds its saved text until the edit commits");
        }

        beginTest ("tabSurvives1000Reparses: text typed in a background tab, the active tab, and every component stay put");
        {
            FmHarness h;
            h.load ("root = Stack([tabs])\n"
                    "tabs = Tabs([tabA, tabB])\n"
                    "tabA = TabItem(\"a\", \"Alpha\", [ta])\n"
                    "ta = TextContent(\"x0\")\n"
                    "tabB = TabItem(\"b\", \"Beta\", [f])\n"
                    "f = Form(\"f\", Buttons([]), [fc])\n"
                    "fc = FormControl(\"Name\", nameInput)\n"
                    "nameInput = Input(\"name\", \"Your name\")\n"
                    "note = \"x\"\n");
            disclosureStillness (h, "tabs", 0, 1, [&] (int i) { h.patch ("ta = TextContent(\"x" + juce::String (i) + "\")\n"); });
        }

        beginTest ("accordionSurvives1000Reparses: text typed in a collapsed item, the open state, and every component stay put");
        {
            FmHarness h;
            h.load ("root = Stack([acc])\n"
                    "acc = Accordion([q1, q2])\n"
                    "q1 = AccordionItem(\"q1\", \"Plain\", [a1])\n"
                    "a1 = TextContent(\"x0\")\n"
                    "q2 = AccordionItem(\"q2\", \"With a field\", [f])\n"
                    "f = Form(\"f\", Buttons([]), [fc])\n"
                    "fc = FormControl(\"Name\", nameInput)\n"
                    "nameInput = Input(\"name\", \"Your name\")\n"
                    "note = \"x\"\n");
            disclosureStillness (h, "acc", -1, 1, [&] (int i) { h.patch ("a1 = TextContent(\"x" + juce::String (i) + "\")\n"); });
        }

        beginTest ("carouselSurvives1000Reparses: the position (page 2) and the Carousel itself stay put");
        {
            FmHarness h;
            h.load ("root = Stack([car])\n"
                    "car = Carousel([[a], [b], [c]])\n"
                    "a = TextContent(\"Page A\")\nb = TextContent(\"Page B\")\nc = TextContent(\"Page C\")\n"
                    "note = \"x\"\n");
            auto* owner = h.at ("car");
            auto* view = dynamic_cast<render::CarouselView*> (owner);
            expect (view != nullptr, "car is a Carousel");

            if (view == nullptr)
                return;

            view->showNext();
            expectEquals (view->currentIndex(), 1, "on the second page");
            int moved = 0, replaced = 0, builds = h.panel.reconciler().builds();
            const auto updatesBefore = h.panel.reconciler().updates();

            for (int i = 0; i < 1000; ++i)
            {
                h.patch ("b = TextContent(\"Page B " + juce::String (i) + "\")\n");
                moved += view->currentIndex() == 1 && view->viewPositionX() == view->pageWidth() ? 0 : 1;
                replaced += h.at ("car") == owner && h.at ("b") != nullptr && h.at ("b")->getParentComponent() != nullptr && h.at ("b")->getParentComponent()->isVisible() ? 0 : 1;
            }

            expectEquals (moved, 0, "the position never moved");
            expectEquals (replaced, 0, "the Carousel and its current page were never replaced");
            expectEquals (h.panel.reconciler().builds(), builds, "no component was built by any re-parse");
            expectGreaterThan (h.panel.reconciler().updates(), updatesBefore, "the page really was updated");
        }

        beginTest ("modalOpenSurvives1000Reparses: an open Modal, the text typed in it and the focus stay put");
        {
            FmHarness h (true);
            h.load ("$show = true\n"
                    "root = Stack([dlg])\n"
                    "dlg = Modal(\"Edit 0\", $show, [f])\n"
                    "f = Form(\"f\", Buttons([]), [fc])\n"
                    "fc = FormControl(\"Name\", nameInput)\n"
                    "nameInput = Input(\"name\", \"Your name\")\n"
                    "note = \"x\"\n");
            auto* owner = h.at ("dlg");
            auto* view = dynamic_cast<render::ModalView*> (owner);
            auto* input = h.at ("nameInput");
            auto* editor = fmEditor (input);
            expect (view != nullptr && editor != nullptr, "dlg is a Modal with a field");

            if (view == nullptr || editor == nullptr)
                return;

            const auto openNow = [&] { return h.panel.overlay().isShowing (view->modalContent()) && h.panel.overlay().isVisible(); };
            expect (openNow(), "open");
            editor->grabKeyboardFocus();
            fmType (h, *editor, "Tarik");
            const auto builds = h.panel.reconciler().builds();
            const auto updates = h.panel.reconciler().updates();
            int closed = 0, changedText = 0, lostFocus = 0, replaced = 0;

            for (int i = 0; i < 1000; ++i)
            {
                h.patch ("dlg = Modal(\"Edit " + juce::String (i + 1) + "\", $show, [f])\n");   // reaches the Modal on every pass
                closed += openNow() ? 0 : 1;
                changedText += editor->getText() == "Tarik" ? 0 : 1;
                lostFocus += editor->hasKeyboardFocus (false) ? 0 : 1;
                replaced += (h.at ("dlg") == owner && h.at ("nameInput") == input && fmEditor (input) == editor) ? 0 : 1;
            }

            expectEquals (closed, 0, "open after every re-parse");
            expectEquals (changedText, 0, "the field kept \"Tarik\"");
            expectEquals (lostFocus, 0, "the field kept the focus");
            expectEquals (replaced, 0, "neither the Modal, the field nor its editor was replaced");
            expectEquals (h.panel.reconciler().builds(), builds, "no component was built by any re-parse");
            expectGreaterThan (h.panel.reconciler().updates(), updates, "the Modal really was updated");
        }

        beginTest ("galleryPreviewSurvives1000Reparses: the open preview, its image and the tiles stay put, nothing is refetched");
        {
            FmHarness h (true);
            std::atomic<int> fetches { 0 };
            h.panel.setImageFetcher ([&fetches, png = fmPng()] (const juce::URL&)
            {
                ++fetches;
                return std::optional<juce::MemoryBlock> (png);
            });
            const auto program = [] (int i)
            {
                return "gal = ImageGallery([{src: \"https://a.b/1.png\"}, {src: \"https://a.b/2.png\", alt: \"Two " + juce::String (i)
                       + "\"}, {src: \"https://a.b/3.png\"}])\n";
            };
            h.load ("root = Stack([gal])\n" + program (0) + "note = \"x\"\n");
            auto* owner = h.at ("gal");
            auto* view = dynamic_cast<render::ImageGalleryView*> (owner);
            expect (view != nullptr && view->tileCount() == 3, "gal is a gallery of three");

            if (view == nullptr || view->tile (2) == nullptr)
                return;

            auto* tile = view->tile (2);
            tile->triggerClick();
            fmPump();
            expect (fmWaitFor ([&] { return view->previewShowsImage(); }), "the preview shows the third image");
            const auto fetched = fetches.load();
            const auto builds = h.panel.reconciler().builds();
            const auto updates = h.panel.reconciler().updates();
            int closed = 0, moved = 0, replaced = 0;

            for (int i = 0; i < 1000; ++i)
            {
                h.patch (program (i + 1));
                closed += view->previewOpen() && view->previewShowsImage() ? 0 : 1;
                moved += view->previewIndex() == 2 ? 0 : 1;
                replaced += h.at ("gal") == owner && view->tile (2) == tile ? 0 : 1;
            }

            expectEquals (closed, 0, "the preview stayed open on its image");
            expectEquals (moved, 0, "on the third image after every re-parse");
            expectEquals (replaced, 0, "neither the gallery nor its tiles were replaced");
            expectEquals (fetches.load(), fetched, "no image was fetched again");
            expectEquals (view->tile (1)->getTitle(), juce::String ("Two 1000"), "the gallery really was updated");
            expectEquals (h.panel.reconciler().builds(), builds, "no component was built by any re-parse");
            expectGreaterThan (h.panel.reconciler().updates(), updates, "the gallery really was updated");
            h.panel.overlay().dismiss();
        }
    }

    /** True when `c` and every parent up to the Panel is visible (the Panel is not on screen, so isShowing() is no help). */
    static bool shownInPanel (FmHarness& h, juce::Component* c)
    {
        for (; c != nullptr && c != &h.panel; c = c->getParentComponent())
            if (! c->isVisible())
                return false;

        return c == &h.panel;
    }

    /** Opens item `fieldItem` (whose content holds `nameInput`), types into it, then leaves the disclosure at `restIndex`
        (another tab, or every accordion item closed: -1) so the field is hidden. 1,000 re-parses that do not reach the
        disclosure, then 1,000 that do (`touch`): the typed text, the open index and every component must not change. */
    void disclosureStillness (FmHarness& h, const juce::String& address, int restIndex, int fieldItem, std::function<void (int)> touch)
    {
        auto* owner = h.at (address);
        auto* view = dynamic_cast<render::DisclosureView*> (owner);
        expect (view != nullptr, address + " is a disclosure");

        if (view == nullptr)
            return;

        view->clickTrigger (fieldItem);
        auto* editor = fmEditor (h.at ("nameInput"));
        expect (editor != nullptr, "the field exists");

        if (editor == nullptr)
            return;

        fmType (h, *editor, "Tarik");
        expectEquals (editor->getText(), juce::String ("Tarik"));
        view->clickTrigger (restIndex < 0 ? fieldItem : restIndex);   // a click on the open accordion item closes it
        expectEquals (view->openIndex(), restIndex, "the field's item is now in the background");
        expect (! shownInPanel (h, h.at ("nameInput")), "the field is hidden");

        auto* input = h.at ("nameInput");
        const auto builds = h.panel.reconciler().builds();
        int changedText = 0, moved = 0, replaced = 0;
        juce::String text = "x";

        for (int i = 0; i < 1000; ++i)
        {
            text << "x";
            h.patch ("note = \"" + text + "\"\n");
            changedText += editor->getText() == "Tarik" ? 0 : 1;
            moved += view->openIndex() == restIndex ? 0 : 1;
            replaced += (h.at (address) == owner && h.at ("nameInput") == input && fmEditor (input) == editor) ? 0 : 1;
        }

        const auto updates = h.panel.reconciler().updates();

        for (int i = 0; i < 1000; ++i)
        {
            touch (i);
            changedText += editor->getText() == "Tarik" ? 0 : 1;
            moved += view->openIndex() == restIndex ? 0 : 1;
            replaced += (h.at (address) == owner && h.at ("nameInput") == input && fmEditor (input) == editor) ? 0 : 1;
        }

        expectEquals (changedText, 0, "the hidden field kept \"Tarik\" through 2,000 re-parses");
        expectEquals (moved, 0, "the open index never moved");
        expectEquals (replaced, 0, "neither the disclosure, the field nor its editor was replaced");
        expectEquals (h.panel.reconciler().builds(), builds, "no component was built by any re-parse");
        expectGreaterThan (h.panel.reconciler().updates(), updates, "the disclosure's content really was updated");

        view->clickTrigger (fieldItem);
        expectEquals (view->openIndex(), fieldItem);
        expect (shownInPanel (h, h.at ("nameInput")), "the field is back");
        expectEquals (editor->getText(), juce::String ("Tarik"), "with its text");
        expectEquals (fmField (h.formState ("f"), "f", "name")["value"].toString(), juce::String ("Tarik"), "and the form kept the value");
    }
};

static ContainerStillnessTests containerStillnessTests;
