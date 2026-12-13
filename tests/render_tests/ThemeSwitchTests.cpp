#include "FormTestHarness.h"
#include "GalleryCatalog.h"
#include "SnapshotCompare.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <map>

using namespace openui;
using namespace openui::formtest;

// Task 0.3 (MOO-948, design 6.2 and 6.6): switching the theme changes how every control looks and nothing else. The same
// components, the same state, the same focus; the picture afterwards is the picture a fresh Panel in that theme draws; no
// component keeps a colour or a built value from the old theme; a thousand switches leave nothing behind.

namespace
{
    constexpr std::array<theme::Theme, 3> tsThemes { theme::Theme::light, theme::Theme::dark, theme::Theme::highContrast };

    const char* tsName (theme::Theme t)
    {
        return t == theme::Theme::light ? "light" : t == theme::Theme::dark ? "dark" : "highContrast";
    }

    /** What a stillness case gives the loop: how to re-parse (the argument counts up), and what is wrong now ("" for nothing). */
    struct TsRig
    {
        std::function<void (int)> reparse;
        std::function<juce::String()> check;
    };

    TsRig tsFailed (const juce::String& why)
    {
        return { [] (int) {}, [why] { return "setup failed: " + why; } };
    }

    template <typename T>
    void tsCollect (juce::Component* c, std::vector<T*>& out)
    {
        if (c == nullptr)
            return;

        if (auto* t = dynamic_cast<T*> (c))
            out.push_back (t);

        for (auto* child : c->getChildren())
            tsCollect<T> (child, out);
    }

    int tsCountDescendants (const juce::Component& c)
    {
        int n = 0;

        for (auto* child : c.getChildren())
            n += 1 + tsCountDescendants (*child);

        return n;
    }

    /** True when `c` is shown, with every parent up to `root`. */
    bool tsLoaded (render::Panel& panel, const juce::String& program)
    {
        panel.push (program);
        panel.end();
        panel.flushForTesting();
        return panel.reconciler().find ("root") != nullptr || ! panel.reconciler().addresses().isEmpty();
    }
}

struct ThemeSwitchTests : juce::UnitTest
{
    ThemeSwitchTests() : juce::UnitTest ("Theme switch", "render") {}

    void runTest() override
    {
        compareHelperTests();
        containerCases();
        formCase();
        freshRenderCase();
        inkCase();
        growthCase();
        lookCase();
    }

    //==========================================================================
    static juce::Image grey (int w, int h, juce::uint8 level)
    {
        juce::Image image (juce::Image::ARGB, w, h, true);
        image.clear (image.getBounds(), juce::Colour (level, level, level));
        return image;
    }

    void compareHelperTests()
    {
        beginTest ("compareHelperMatchesIdentical");
        {
            const auto d = tests::diffImages (grey (100, 100, 128), grey (100, 100, 128));
            expectEquals (d.differing, 0);
            expectEquals (d.total, 10000);
            expect (! d.sizeMismatch);
            expect (tests::imagesMatch (d));
        }

        beginTest ("compareHelperIgnoresOffByTwo");
        {
            auto b = grey (100, 100, 128);

            for (int i = 0; i < 100; ++i)
                b.setPixelAt (i, 7, juce::Colour ((juce::uint8) 130, (juce::uint8) 126, (juce::uint8) 130));   // every channel within 2

            const auto d = tests::diffImages (grey (100, 100, 128), b);
            expectEquals (d.differing, 0, "a difference of 2 in a channel is not a difference");
            expect (tests::imagesMatch (d));
        }

        beginTest ("compareHelperFailsAboveOnePerMille: 0.2% of the pixels off by 3");
        {
            auto b = grey (100, 100, 128);

            for (int i = 0; i < 20; ++i)   // 20 of 10,000 pixels
                b.setPixelAt (i, 0, juce::Colour ((juce::uint8) 131, (juce::uint8) 128, (juce::uint8) 128));

            const auto d = tests::diffImages (grey (100, 100, 128), b);
            expectEquals (d.differing, 20);
            expect (! tests::imagesMatch (d), "0.2% is over the 0.1% default");
            expect (tests::imagesMatch (d, 0.003), "and under a looser fraction");
            expect (tests::imagesMatch (tests::diffImages (grey (100, 100, 128), b, 3)), "or under a looser tolerance");
        }

        beginTest ("compareHelperFailsOnSizeMismatch");
        {
            const auto d = tests::diffImages (grey (100, 100, 128), grey (100, 101, 128));
            expect (d.sizeMismatch);
            expect (! tests::imagesMatch (d), "images of different sizes never match");
            expect (! tests::imagesMatch (tests::diffImages (juce::Image(), juce::Image())), "nothing compared is not a match either");
        }
    }

    //==========================================================================
    void runCase (const juce::String& name, bool shown, const std::function<TsRig (FmHarness&)>& setup)
    {
        FmHarness h (shown);
        const auto rig = setup (h);
        expectEquals (rig.check(), juce::String(), name + ": before any switch");
        int step = 0;

        for (const auto th : { theme::Theme::dark, theme::Theme::highContrast, theme::Theme::light })
        {
            rig.reparse (step++);
            h.panel.setTheme (th);
            expect (h.panel.theme() == th, name + ": the Panel is " + tsName (th));
            expectEquals (rig.check(), juce::String(), name + ": right after switching to " + tsName (th));

            for (int i = 0; i < 10; ++i)
                rig.reparse (step++);

            expectEquals (rig.check(), juce::String(), name + ": after re-parses in " + tsName (th));
        }

        expect (h.panel.theme() == theme::Theme::light, name + ": back to light");
    }

    void containerCases()
    {
        beginTest ("everyContainerStillnessCaseSurvivesThemeSwitches: re-parse, light to dark, re-parse, dark to contrast, back");
        runCase ("table page", false, [this] (FmHarness& h) { return tableRig (h); });
        runCase ("typed cell", false, [this] (FmHarness& h) { return cellRig (h); });
        runCase ("tab", false, [this] (FmHarness& h) { return disclosureRig (h, true); });
        runCase ("accordion", false, [this] (FmHarness& h) { return disclosureRig (h, false); });
        runCase ("carousel", false, [this] (FmHarness& h) { return carouselRig (h); });
        runCase ("open modal", true, [this] (FmHarness& h) { return modalRig (h); });
        runCase ("gallery preview", true, [this] (FmHarness& h) { return galleryRig (h); });
    }

    TsRig tableRig (FmHarness& h)
    {
        juce::StringArray rows;

        for (int i = 0; i < 25; ++i)
            rows.add (juce::String (i));

        h.load ("root = Stack([tbl])\ntbl = Table([Col(\"N\", n)])\nn = [" + rows.joinIntoString (", ") + "]\nnote = \"x\"\n");
        auto* table = h.at ("tbl");
        auto* view = dynamic_cast<render::TableView*> (table);

        if (view == nullptr)
            return tsFailed ("tbl is not a Table");

        view->setPage (2);
        return { [&h, rows] (int i)
                 {
                     auto changed = rows;
                     changed.set (0, juce::String (1000 + i));
                     h.patch ("n = [" + changed.joinIntoString (", ") + "]\n");   // reaches the Table
                 },
                 [&h, table, view]() -> juce::String
                 {
                     if (h.at ("tbl") != table)         return "the Table was replaced";
                     if (view->currentPage() != 2)      return "the page moved to " + juce::String (view->currentPage());
                     if (view->pageCount() != 3)        return "the page count is " + juce::String (view->pageCount());
                     return {};
                 } };
    }

    TsRig cellRig (FmHarness& h)
    {
        const juce::String head ("root = Stack([tbl, note])\n"
                                 "tbl = EditableTable(\"roster\", [colName, colRole], [row1, row2])\n"
                                 "colName = { type: \"text\", key: \"name\", header: \"Name\" }\n"
                                 "colRole = { type: \"text\", key: \"role\", header: \"Role\" }\n"
                                 "row1 = { id: \"1\", values: [\"Alex\", \"eng\"] }\n");
        h.load (head + "row2 = { id: \"2\", values: [\"Jamie\", \"design\"] }\nnote = \"x\"\n");
        auto* table = h.at ("tbl");
        auto* view = dynamic_cast<render::EditableTableView*> (table);

        if (view == nullptr)
            return tsFailed ("tbl is not an EditableTable");

        view->clickCell (0, 0);
        view->clickCell (0, 0);
        auto* editor = view->cellEditor();

        if (editor == nullptr)
            return tsFailed ("no cell editor");

        editor->setText ("Al", false);
        editor->setCaretPosition (2);
        return { [&h] (int i) { h.patch ("row2 = { id: \"2\", values: [\"Jamie" + juce::String (i) + "\", \"design\"] }\n"); },
                 [&h, table, view, editor]() -> juce::String
                 {
                     if (h.at ("tbl") != table || view->cellEditor() != editor)  return "the table or its editor was replaced";
                     if (! view->isEditing())                                   return "the cell stopped being edited";
                     if (editor->getText() != "Al")                             return "the editor text is \"" + editor->getText() + "\"";
                     if (editor->getCaretPosition() != 2)                       return "the caret moved to " + juce::String (editor->getCaretPosition());
                     return {};
                 } };
    }

    /** A tab or accordion item with a typed field, left in the background. */
    TsRig disclosureRig (FmHarness& h, bool tabs)
    {
        const juce::String field ("f = Form(\"f\", Buttons([]), [fc])\nfc = FormControl(\"Name\", nameInput)\n"
                                  "nameInput = Input(\"name\", \"Your name\")\nnote = \"x\"\n");
        h.load (tabs ? "root = Stack([tabs])\ntabs = Tabs([tabA, tabB])\ntabA = TabItem(\"a\", \"Alpha\", [ta])\n"
                       "ta = TextContent(\"x0\")\ntabB = TabItem(\"b\", \"Beta\", [f])\n" + field
                     : "root = Stack([acc])\nacc = Accordion([q1, q2])\nq1 = AccordionItem(\"q1\", \"Plain\", [ta])\n"
                       "ta = TextContent(\"x0\")\nq2 = AccordionItem(\"q2\", \"With a field\", [f])\n" + field);
        const juce::String address = tabs ? "tabs" : "acc";
        const int restIndex = tabs ? 0 : -1;
        auto* owner = h.at (address);
        auto* view = dynamic_cast<render::DisclosureView*> (owner);

        if (view == nullptr)
            return tsFailed (address + " is not a disclosure");

        view->clickTrigger (1);
        auto* input = h.at ("nameInput");
        auto* editor = fmEditor (input);

        if (editor == nullptr)
            return tsFailed ("no field");

        fmType (h, *editor, "Tarik");
        view->clickTrigger (tabs ? 0 : 1);   // another tab; a click on the open accordion item closes it
        return { [&h] (int i) { h.patch ("ta = TextContent(\"x" + juce::String (i + 1) + "\")\n"); },
                 [&h, address, owner, view, input, editor, restIndex]() -> juce::String
                 {
                     if (h.at (address) != owner || h.at ("nameInput") != input || fmEditor (input) != editor)
                         return "the disclosure, the field or its editor was replaced";

                     if (view->openIndex() != restIndex)         return "the open index is " + juce::String (view->openIndex());
                     if (editor->getText() != "Tarik")           return "the hidden field holds \"" + editor->getText() + "\"";
                     return {};
                 } };
    }

    TsRig carouselRig (FmHarness& h)
    {
        h.load ("root = Stack([car])\ncar = Carousel([[a], [b], [c]])\n"
                "a = TextContent(\"Page A\")\nb = TextContent(\"Page B\")\nc = TextContent(\"Page C\")\n");
        auto* owner = h.at ("car");
        auto* view = dynamic_cast<render::CarouselView*> (owner);

        if (view == nullptr)
            return tsFailed ("car is not a Carousel");

        view->showNext();
        return { [&h] (int i) { h.patch ("b = TextContent(\"Page B " + juce::String (i) + "\")\n"); },
                 [&h, owner, view]() -> juce::String
                 {
                     if (h.at ("car") != owner)                                         return "the Carousel was replaced";
                     if (view->currentIndex() != 1)                                     return "the index is " + juce::String (view->currentIndex());
                     if (view->viewPositionX() != view->pageWidth())                    return "the position moved";
                     return {};
                 } };
    }

    TsRig modalRig (FmHarness& h)
    {
        h.load ("$show = true\nroot = Stack([dlg])\ndlg = Modal(\"Edit 0\", $show, [f])\n"
                "f = Form(\"f\", Buttons([]), [fc])\nfc = FormControl(\"Name\", nameInput)\nnameInput = Input(\"name\", \"Your name\")\n");
        auto* owner = h.at ("dlg");
        auto* view = dynamic_cast<render::ModalView*> (owner);
        auto* input = h.at ("nameInput");
        auto* editor = fmEditor (input);

        if (view == nullptr || editor == nullptr)
            return tsFailed ("no Modal with a field");

        editor->grabKeyboardFocus();
        fmType (h, *editor, "Tarik");
        return { [&h] (int i) { h.patch ("dlg = Modal(\"Edit " + juce::String (i + 1) + "\", $show, [f])\n"); },
                 [&h, owner, view, input, editor]() -> juce::String
                 {
                     if (h.at ("dlg") != owner || h.at ("nameInput") != input || fmEditor (input) != editor)  return "the Modal or its field was replaced";
                     if (! (h.panel.overlay().isShowing (view->modalContent()) && h.panel.overlay().isVisible()))  return "the Modal closed";
                     if (editor->getText() != "Tarik")                                  return "the field holds \"" + editor->getText() + "\"";
                     if (! editor->hasKeyboardFocus (false))                            return "the field lost the focus";
                     return {};
                 } };
    }

    TsRig galleryRig (FmHarness& h)
    {
        auto fetches = std::make_shared<std::atomic<int>> (0);
        h.panel.setImageFetcher ([fetches, png = fmPng()] (const juce::URL&)
        {
            ++*fetches;
            return std::optional<juce::MemoryBlock> (png);
        });
        const auto program = [] (int i)
        {
            return "gal = ImageGallery([{src: \"https://a.b/1.png\"}, {src: \"https://a.b/2.png\", alt: \"Two " + juce::String (i)
                   + "\"}, {src: \"https://a.b/3.png\"}])\n";
        };
        h.load ("root = Stack([gal])\n" + program (0));
        auto* owner = h.at ("gal");
        auto* view = dynamic_cast<render::ImageGalleryView*> (owner);

        if (view == nullptr || view->tile (2) == nullptr)
            return tsFailed ("no gallery of three");

        auto* tile = view->tile (2);
        tile->triggerClick();
        fmPump();

        if (! fmWaitFor ([view] { return view->previewShowsImage(); }))
            return tsFailed ("the preview shows no image");

        const auto fetched = fetches->load();
        return { [&h, program] (int i) { h.patch (program (i + 1)); },
                 [&h, owner, view, tile, fetches, fetched]() -> juce::String
                 {
                     if (h.at ("gal") != owner || view->tile (2) != tile)    return "the gallery or a tile was replaced";
                     if (! (view->previewOpen() && view->previewShowsImage())) return "the preview closed or lost its image";
                     if (view->previewIndex() != 2)                          return "the preview moved to " + juce::String (view->previewIndex());
                     if (fetches->load() != fetched)                         return "an image was fetched again";
                     return {};
                 } };
    }

    //==========================================================================
    void formCase()
    {
        beginTest ("formStillnessSurvivesThemeSwitch: focus, caret, typed text and slider through every theme");
        FmHarness h (true);
        h.load (gallery::sampleFormProgram());
        std::map<juce::String, render::RenderedComponent*> seen;

        for (const auto& address : h.panel.reconciler().addresses())
            seen.emplace (address, h.at (address));

        auto* email = fmEditor (h.at ("emailInput"));
        auto* name = fmEditor (h.at ("nameInput"));
        auto* slider = fmFind<juce::Slider> (h.at ("volume"));
        expect (email != nullptr && name != nullptr && slider != nullptr, "the form has its controls");

        if (email == nullptr || name == nullptr || slider == nullptr)
            return;

        email->insertTextAtCaret ("world");
        email->setCaretPosition (2);
        fmPump();
        h.panel.flushForTesting();
        name->grabKeyboardFocus();
        fmType (h, *name, "hello");
        name->setCaretPosition (3);
        slider->onDragStart();
        slider->setValue (42.0, juce::sendNotificationSync);
        slider->onDragEnd();
        fmPump();
        h.panel.flushForTesting();

        const auto check = [&] (const juce::String& when)
        {
            int replaced = 0;

            for (const auto& [address, pointer] : seen)
                replaced += h.at (address) == pointer ? 0 : 1;

            expectEquals (replaced, 0, when + ": every control is the same object");
            expect (name->hasKeyboardFocus (false), when + ": the name field keeps the focus");
            expectEquals (name->getText(), juce::String ("hello"), when + ": name text");
            expectEquals (name->getCaretPosition(), 3, when + ": name caret");
            expectEquals (email->getText(), juce::String ("world"), when + ": email text");
            expectEquals (email->getCaretPosition(), 2, when + ": email caret");
            expect (juce::approximatelyEqual (slider->getValue(), 42.0), when + ": the slider is at 42");
            expectEquals ((double) h.state ("$volume")[0], 42.0, when + ": the store holds 42");
            expectEquals (juce::String (h.state ("$name").toString()), juce::String ("hello"), when + ": the store holds the name");
        };

        check ("before");
        int tick = 0;

        for (const auto th : { theme::Theme::dark, theme::Theme::highContrast, theme::Theme::light })
        {
            h.panel.setTheme (th);
            check (juce::String ("switched to ") + tsName (th));

            for (int i = 0; i < 10; ++i, ++tick)   // a re-read that reaches the focused field's own props, as StillnessTests does
                h.patch ("status = TextContent(\"tick " + juce::String (tick) + "\")\n"
                         "nameInput = Input(\"name\", \"Your name " + juce::String (tick) + "\", \"text\", {required: true}, $name)\n");

            check (juce::String ("re-read in ") + tsName (th));
        }
    }

    //==========================================================================
    /** Loads `program` into `h` (not shown), settles images, and snapshots it 480 wide at its preferred height. */
    static juce::Image settledRender (FmHarness& h, const juce::String& program, bool load)
    {
        h.panel.setImageFetcher (fmCannedImages());   // no network: a small PNG for every image URL

        if (load)
        {
            h.panel.setSize (480, 1200);
            h.panel.setVisible (true);
            tsLoaded (h.panel, program);
        }

        fmPump (60);   // image workers and posted messages
        h.panel.flushForTesting();
        return tests::renderAt (h.panel, 480);
    }

    void freshRenderCase()
    {
        beginTest ("switchedRenderEqualsFreshRender: every gallery sample, each theme, render light, switch, compare with a fresh Panel");
        struct Row { double fraction; juce::String title, theme; };
        std::vector<Row> rows;
        int compared = 0;

        for (const auto& sample : gallery::componentSamples())
        {
            if (sample.chunks.empty())
                continue;

            for (const auto target : tsThemes)
            {
                // The start is a different theme from the target, so the switch is a real one: light for the dark and
                // high contrast targets, dark for the light target.
                const auto start = target == theme::Theme::light ? theme::Theme::dark : theme::Theme::light;
                FmHarness switched, fresh;
                switched.panel.setTheme (start);
                const auto before = settledRender (switched, sample.chunks.front(), true);   // paints once in `start`, so any cache is filled
                switched.panel.setTheme (target);
                const auto after = settledRender (switched, {}, false);
                expect (! tests::imagesMatch (tests::diffImages (before, after)), sample.title + " in " + tsName (target) + ": the switch changed the picture");

                fresh.panel.setTheme (target);
                const auto reference = settledRender (fresh, sample.chunks.front(), true);

                const auto d = tests::diffImages (after, reference);
                ++compared;
                rows.push_back ({ d.fraction(), sample.title, tsName (target) });
                expect (tests::imagesMatch (d), sample.title + " in " + tsName (target) + ": " + juce::String (d.differing) + " of "
                                                 + juce::String (d.total) + " pixels differ" + (d.sizeMismatch ? " (sizes differ)" : ""));
            }
        }

        std::sort (rows.begin(), rows.end(), [] (const Row& a, const Row& b) { return a.fraction > b.fraction; });

        for (size_t i = 0; i < std::min<size_t> (3, rows.size()); ++i)
            logMessage ("theme switch, worst " + juce::String ((int) i + 1) + ": " + rows[i].title + " in " + rows[i].theme + " differs in "
                        + juce::String (rows[i].fraction * 100.0, 4) + "% of pixels");

        logMessage ("theme switch: " + juce::String (compared) + " sample renders compared");
        expect (compared > 0, "the sweep compared something");
    }

    //==========================================================================
    void inkCase()
    {
        beginTest ("cachedTextColourChangesOnSwitch: the colour each text is painted in is the theme's, after every switch");
        const juce::String program ("root = Stack([val, bold, body, tag, code, f])\n"
                                    "val = Text(\"number\", \"$48,200\", \"+8.1%\", \"metric\", \"lg\")\n"
                                    "bold = BoldText(\"text\", \"Heavy\", \"sub\")\n"
                                    "body = TextContent(\"Plain text\")\n"
                                    "tag = Label(\"A label\")\n"
                                    "code = CodeBlock(\"cpp\", \"int x = 1;\")\n"
                                    "f = Form(\"f\", Buttons([send]), [fc])\n"
                                    "fc = FormControl(\"Name\", nameInput)\n"
                                    "nameInput = Input(\"name\", \"Your name\")\n"
                                    "send = Button(\"Send\", @ToAssistant(\"Send\"), \"primary\")\n");
        FmHarness h;
        h.panel.setSize (480, 900);
        tsLoaded (h.panel, program);
        std::map<theme::Theme, std::vector<std::optional<juce::Colour>>> inkOf;   // each theme's inks from a fresh Panel, in tree order

        for (const auto th : tsThemes)
        {
            FmHarness fresh;
            fresh.panel.setSize (480, 900);
            fresh.panel.setTheme (th);
            tsLoaded (fresh.panel, program);
            std::vector<render::InkProbe*> probes;
            tsCollect<render::InkProbe> (&fresh.panel, probes);

            for (auto* probe : probes)
                inkOf[th].push_back (probe->paintedInk());
        }

        std::vector<render::InkProbe*> probes;
        tsCollect<render::InkProbe> (&h.panel, probes);
        expectGreaterOrEqual ((int) probes.size(), 7, "Text, BoldText, TextContent, Label, CodeBlock, Button and Input all report their ink");
        expect (inkOf[theme::Theme::light] != inkOf[theme::Theme::dark], "the themes really do paint text differently");

        for (const auto th : { theme::Theme::dark, theme::Theme::highContrast, theme::Theme::light, theme::Theme::highContrast })
        {
            h.panel.setTheme (th);
            h.panel.flushForTesting();
            const auto& tokens = theme::tokensFor (th);
            const auto& expected = inkOf[th];
            expectEquals ((int) probes.size(), (int) expected.size(), juce::String (tsName (th)) + ": the same probes as a fresh Panel");

            for (size_t i = 0; i < std::min (probes.size(), expected.size()); ++i)
            {
                const auto now = probes[i]->paintedInk();
                expect (now.has_value() == expected[i].has_value()
                            && (! now.has_value() || *now == *expected[i]),
                        juce::String (tsName (th)) + ": probe " + juce::String ((int) i) + " paints "
                            + (now ? now->toDisplayString (true) : "nothing") + ", a fresh Panel paints "
                            + (expected[i] ? expected[i]->toDisplayString (true) : "nothing"));
            }

            // The plain text is the theme's `ink` and the code is its `codePlain`: the token itself, not only "something changed".
            const auto inkFor = [&] (const juce::String& address) -> std::optional<juce::Colour>
            {
                auto* probe = dynamic_cast<render::InkProbe*> (h.at (address));
                return probe != nullptr ? probe->paintedInk() : std::nullopt;
            };
            const auto body = inkFor ("body"), code = inkFor ("code");
            expect (body.has_value() && *body == tokens.ink, juce::String (tsName (th)) + ": TextContent paints the ink token");
            expect (code.has_value() && *code == tokens.codePlain, juce::String (tsName (th)) + ": CodeBlock paints the codePlain token");
        }
    }

    //==========================================================================
    void growthCase()
    {
        beginTest ("setTheme1000TimesNoGrowth: looks, children, desktop windows and every component stay as they were");
        FmHarness h (true);
        h.load ("$show = true\nroot = Stack([tbl, dlg])\ntbl = Table([Col(\"N\", n)])\nn = [1, 2, 3]\n"
                "dlg = Modal(\"Edit\", $show, [f])\nf = Form(\"f\", Buttons([]), [fc])\nfc = FormControl(\"Name\", nameInput)\n"
                "nameInput = Input(\"name\", \"Your name\")\n");
        expect (h.panel.overlay().isVisible(), "the Modal is open");
        std::map<juce::String, render::RenderedComponent*> seen;

        for (const auto& address : h.panel.reconciler().addresses())
            seen.emplace (address, h.at (address));

        std::vector<juce::Component*> everyComponent;   // all of them, not only the addressed ones: a child rebuilt on a look change shows here
        tsCollect<juce::Component> (&h.panel, everyComponent);
        // JUCE deletes and recreates every TextEditor's caret on each look change (juce_TextEditor.cpp:418-422), so
        // a CaretComponent is never the same object afterwards. Drop carets from both lists and compare their count.
        const auto dropCarets = [] (std::vector<juce::Component*>& list)
        {
            const auto before = list.size();
            list.erase (std::remove_if (list.begin(), list.end(),
                                        [] (juce::Component* c) { return dynamic_cast<juce::CaretComponent*> (c) != nullptr; }),
                        list.end());
            return before - list.size();
        };
        const auto caretsBefore = dropCarets (everyComponent);
        const auto looks = theme::OpenUILookAndFeel::liveCount();
        const auto children = h.panel.getNumChildComponents();
        const auto descendants = tsCountDescendants (h.panel);
        const auto windows = juce::Desktop::getInstance().getNumComponents();   // juce_Desktop.h:248

        for (int i = 0; i < 1000; ++i)
            h.panel.setTheme (tsThemes[(size_t) ((i + 1) % 3)]);

        fmPump();   // anything a look change posted has run before anything is counted
        int replaced = 0;

        for (const auto& [address, pointer] : seen)
            replaced += h.at (address) == pointer ? 0 : 1;

        std::vector<juce::Component*> after;
        tsCollect<juce::Component> (&h.panel, after);
        expectEquals (dropCarets (after), caretsBefore, "no caret was lost or gained");
        expect (after == everyComponent, "every component in the tree is the same object, in the same order");
        expectEquals (theme::OpenUILookAndFeel::liveCount(), looks, "no look was made or lost");
        expectEquals (h.panel.getNumChildComponents(), children, "the Panel has the same children");
        expectEquals (tsCountDescendants (h.panel), descendants, "and the same descendants");
        expectEquals (juce::Desktop::getInstance().getNumComponents(), windows, "no window was opened");
        expectEquals (replaced, 0, "every component is the same object");
        expect (h.panel.overlay().isVisible(), "the Modal is still open");
    }

    //==========================================================================
    void lookCase()
    {
        beginTest ("oldLookClearedFromEveryComponent: after each switch no descendant holds another theme's look");

        for (const auto& sample : gallery::componentSamples())
        {
            if (sample.chunks.empty())
                continue;

            FmHarness h;
            h.panel.setImageFetcher (fmCannedImages());
            h.panel.setSize (480, 1200);
            tsLoaded (h.panel, sample.chunks.front());

            for (const auto th : { theme::Theme::dark, theme::Theme::highContrast, theme::Theme::light, theme::Theme::dark })
            {
                h.panel.setTheme (th);
                std::vector<juce::Component*> all;
                tsCollect<juce::Component> (&h.panel, all);
                int wrong = 0;

                for (auto* c : all)
                    if (auto* look = dynamic_cast<theme::OpenUILookAndFeel*> (&c->getLookAndFeel()))
                        wrong += look->theme() == th ? 0 : 1;

                expectEquals (wrong, 0, sample.title + ": components on another theme's look after switching to " + tsName (th));
            }
        }
    }
};

static ThemeSwitchTests themeSwitchTests;
