#include "../FormTestHarness.h"
#include "../EditableTableTestHelpers.h"
#include <openui_juce/components/cards/Calendar.h>

using namespace openui;
using namespace openui::formtest;
using namespace openui::render::cards;

// Milestone 5, task 3.3: the DatePicker field, its Calendar popover, and the EditableTable date cell that opens the same popover.
// Only `closesOnEscapeOutsideClickAndFocusLoss` opens a real desktop window (it needs real keyboard focus); every other test runs
// on an unshown Panel and drives the components with real KeyPress and MouseEvent values.

namespace
{
    const char* const dpProgram =
        "root = Stack([dp, other])\n"
        "dp = DatePicker(\"when\", \"single\", {}, \"2026-03-07\")\n"
        "other = Input(\"other\")\n";

    const char* const dpRangeProgram =
        "root = Stack([dp])\n"
        "dp = DatePicker(\"span\", \"range\")\n";

    /** A real mouse-down on `c` at `p` (local), as the OS would deliver it. */
    void dpPress (juce::Component& c, juce::Point<int> p, int buttons = juce::ModifierKeys::leftButtonModifier)
    {
        const auto at = p.toFloat();
        const auto now = juce::Time::getCurrentTime();
        c.mouseDown (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (buttons), 1.0f,
                                       0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, at, now, 1, false));
    }

    void dpClickDay (Calendar& cal, Ymd day)
    {
        dpPress (cal, cal.cellBounds (day).getCentre());
    }

    /** A mouse-down at `p` (the host's coordinates) on whatever the overlay host has there: the popover's scrim when one is open. */
    void dpClickHost (render::OverlayHost& host, juce::Point<int> p)
    {
        if (auto* target = host.getComponentAt (p))
            dpPress (*target, target->getLocalPoint (&host, p));
    }

    DatePickerView* dpView (FmHarness& h, const char* name = "dp")  { return dynamic_cast<DatePickerView*> (h.at (name)); }

    bool dpSame (Ymd a, int y, int m, int d)  { return a.y == y && a.m == m && a.d == d; }

    juce::var dpStored (FmHarness& h, const char* field = "when")  { return h.formState ({})[field]["value"]; }

    juce::Image dpRender (juce::Component& c)
    {
        juce::Image img (juce::Image::ARGB, std::max (1, c.getWidth()), std::max (1, c.getHeight()), true);
        juce::Graphics g (img);
        c.paintEntireComponent (g, false);
        return img;
    }

    /** How many pixels the component actually painted (alpha above zero). */
    int dpPaintedPixels (juce::Component& c)
    {
        const auto img = dpRender (c);
        int n = 0;

        for (int y = 0; y < img.getHeight(); ++y)
            for (int x = 0; x < img.getWidth(); ++x)
                n += img.getPixelAt (x, y).getAlpha() > 0 ? 1 : 0;

        return n;
    }

    /** How many painted pixels are clearly coloured (channels more than 50 apart): the live-accent orange shows, greys do not. */
    int dpColouredPixels (juce::Component& c)
    {
        const auto img = dpRender (c);
        int n = 0;

        for (int y = 0; y < img.getHeight(); ++y)
            for (int x = 0; x < img.getWidth(); ++x)
            {
                const auto p = img.getPixelAt (x, y);
                const auto hi = std::max ({ p.getRed(), p.getGreen(), p.getBlue() }), lo = std::min ({ p.getRed(), p.getGreen(), p.getBlue() });
                n += p.getAlpha() > 200 && hi - lo > 50 ? 1 : 0;
            }

        return n;
    }
}

struct DatePickerTests : juce::UnitTest
{
    DatePickerTests() : juce::UnitTest ("DatePicker", "render") {}

    void runTest() override
    {
        beginTest ("pickWritesIsoText");
        {
            FmHarness h;
            h.load (dpProgram);
            auto* v = dpView (h);
            expect (v != nullptr, "the DatePicker exists");

            if (v != nullptr)
            {
                expectEquals (v->shownText(), juce::String ("Mar 7, 2026"), "the literal value shows as MMM d, yyyy");
                dpPress (*h.at ("dp"), { 10, 10 });
                expect (v->isCalendarOpen() && h.panel.overlay().isPopoverShowing(), "a click opens the popover");
                auto* cal = v->calendar();
                expect (cal != nullptr && dpSame (cal->focusDay(), 2026, 3, 7), "it opens on the selected month, focus on the selected day");

                if (cal != nullptr)
                {
                    dpClickDay (*cal, { 2026, 3, 15 });
                    expectEquals (dpStored (h).toString(), juce::String ("2026-03-15"), "the store holds ISO text");
                    expectEquals (v->shownText(), juce::String ("Mar 15, 2026"));
                }
            }
        }

        beginTest ("rangeWritesFromTo");
        {
            FmHarness h;
            h.load (dpRangeProgram);
            auto* v = dpView (h);
            expect (v != nullptr, "range DatePicker exists");

            if (v != nullptr)
            {
                expectEquals (v->shownText(), juce::String ("Select a range"));
                dpPress (*h.at ("dp"), { 10, 10 });
                auto* cal = v->calendar();
                expect (cal != nullptr, "open");

                if (cal != nullptr)
                {
                    cal->setFocusDay ({ 2026, 3, 1 });
                    dpClickDay (*cal, { 2026, 3, 5 });
                    expectEquals (dpStored (h, "span")["from"].toString(), juce::String ("2026-03-05"), "first click is from");
                    expectEquals (v->shownText(), juce::String ("Mar 5, 2026"), "from alone shows one date (Ruling 2)");
                    dpClickDay (*cal, { 2026, 3, 12 });
                    expectEquals (dpStored (h, "span")["from"].toString(), juce::String ("2026-03-05"));
                    expectEquals (dpStored (h, "span")["to"].toString(), juce::String ("2026-03-12"), "second click is to");
                    expectEquals (v->shownText(), juce::String ("Mar 5, 2026 - Mar 12, 2026"));
                    dpClickDay (*cal, { 2026, 3, 20 });
                    expectEquals (dpStored (h, "span")["from"].toString(), juce::String ("2026-03-20"), "a click on a full range starts a new one");
                    expect (dpStored (h, "span")["to"].toString().isEmpty(), "with no end");
                    dpClickDay (*cal, { 2026, 3, 10 });
                    expectEquals (dpStored (h, "span")["from"].toString(), juce::String ("2026-03-10"), "an end before the start swaps them");
                    expectEquals (dpStored (h, "span")["to"].toString(), juce::String ("2026-03-20"));
                }
            }
        }

        beginTest ("staysOpenAfterPick");
        {
            FmHarness h;
            h.load (dpProgram);
            auto* v = dpView (h);
            expect (v != nullptr, "the DatePicker exists");

            if (v != nullptr)
            {
                dpPress (*h.at ("dp"), { 10, 10 });
                auto* cal = v->calendar();
                juce::Component::SafePointer<Calendar> keep (cal);
                expect (cal != nullptr, "a click opens the calendar");

                if (cal != nullptr)
                {
                    dpClickDay (*cal, { 2026, 3, 9 });
                    expect (h.panel.overlay().isPopoverShowing() && v->calendar() == keep.getComponent(), "same popover after a pick");
                    dpClickDay (*cal, { 2026, 3, 10 });
                    expectEquals (dpStored (h).toString(), juce::String ("2026-03-10"), "a second pick still lands");
                    expect (h.panel.overlay().isPopoverShowing(), "and it is still open");
                }
            }
        }

        beginTest ("closesOnEscapeOutsideClickAndFocusLoss");   // OPENS A DESKTOP WINDOW: focus is real here
        {
            FmHarness h (true);
            h.load (dpProgram);
            auto* v = dpView (h);
            auto& host = h.panel.overlay();
            expect (v != nullptr, "exists");

            if (v != nullptr)
            {
                auto* field = h.at ("dp");
                dpPress (*field, { 10, 10 });
                expect (host.isPopoverShowing(), "open");
                h.panel.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
                expect (! host.isPopoverShowing() && ! v->isCalendarOpen(), "Escape closes it");
                fmPump();
                expect (field->hasKeyboardFocus (false), "and focus returns to the field");

                dpPress (*field, { 10, 10 });
                expect (host.isPopoverShowing(), "reopened");
                dpClickHost (host, { 400, 600 });
                expect (! host.isPopoverShowing(), "an outside click closes it");

                dpPress (*field, { 10, 10 });
                expect (host.isPopoverShowing(), "reopened again");

                if (auto* other = fmEditor (h.at ("other")))
                {
                    other->grabKeyboardFocus();
                    fmPump();
                    expect (! host.isPopoverShowing(), "focus moving to another control closes it");
                }
            }
        }

        beginTest ("clickingTheFieldWhileOpenClosesIt (Ruling 5: the anchor click toggles)");
        {
            FmHarness h;
            h.load (dpProgram);
            auto* v = dpView (h);

            if (v != nullptr)
            {
                auto* field = h.at ("dp");
                auto& host = h.panel.overlay();
                dpPress (*field, { 10, 10 });
                expect (host.isPopoverShowing(), "open");
                dpClickHost (host, host.getLocalPoint (field, juce::Point<int> (10, 10)));
                expect (! host.isPopoverShowing() && ! v->isCalendarOpen(), "a click on the anchor closes it");
                expect (! v->isCalendarOpen(), "and does not reopen it");
                dpPress (*field, { 10, 10 });
                expect (host.isPopoverShowing(), "the next click opens it again");
            }
        }

        beginTest ("keyboardNavigation");
        {
            FmHarness h;
            h.load (dpProgram);
            auto* v = dpView (h);

            expect (v != nullptr, "the DatePicker exists");

            if (v != nullptr)
            {
                dpPress (*h.at ("dp"), { 10, 10 });
                auto* cal = v->calendar();
                expect (cal != nullptr, "a click opens the calendar");

                if (cal != nullptr)
                {
                    const auto key = [&] (int code, int mods = 0) { return cal->keyPressed (juce::KeyPress (code, juce::ModifierKeys (mods), 0)); };
                    cal->setFocusDay ({ 2026, 3, 10 });
                    expect (key (juce::KeyPress::rightKey) && dpSame (cal->focusDay(), 2026, 3, 11), "right is the next day");
                    expect (key (juce::KeyPress::downKey) && dpSame (cal->focusDay(), 2026, 3, 18), "down is the next week");
                    expect (key (juce::KeyPress::leftKey) && dpSame (cal->focusDay(), 2026, 3, 17), "left is the previous day");
                    expect (key (juce::KeyPress::upKey) && dpSame (cal->focusDay(), 2026, 3, 10), "up is the previous week");
                    expect (key (juce::KeyPress::pageDownKey) && dpSame (cal->focusDay(), 2026, 4, 10), "Page Down is the next month");
                    expectEquals (cal->monthBox().getSelectedId(), 4, "the month drop-down follows");
                    expect (key (juce::KeyPress::pageUpKey) && key (juce::KeyPress::pageUpKey) && dpSame (cal->focusDay(), 2026, 2, 10), "Page Up twice");
                    cal->setFocusDay ({ 2026, 3, 31 });
                    key (juce::KeyPress::rightKey);
                    expect (dpSame (cal->focusDay(), 2026, 4, 1) && cal->monthBox().getSelectedId() == 4, "arrows carry the view across a month end");
                    cal->setFocusDay ({ 1900, 1, 1 });
                    key (juce::KeyPress::leftKey);
                    key (juce::KeyPress::pageUpKey);
                    expect (dpSame (cal->focusDay(), 1900, 1, 1), "the window's start clamps");
                    cal->setFocusDay ({ 2026, 3, 10 });
                    expect (! key (juce::KeyPress::tabKey), "other keys are not used");
                    expect (key (juce::KeyPress::returnKey), "Enter is used");
                    expectEquals (dpStored (h).toString(), juce::String ("2026-03-10"), "Enter picks the focused day");
                    expect (h.panel.overlay().isPopoverShowing(), "and the popover stays open");
                }
            }
        }

        beginTest ("fieldKeysOpenTheCalendar");
        {
            FmHarness h;
            h.load (dpProgram);
            auto* field = h.at ("dp");
            expect (field->keyPressed (juce::KeyPress (juce::KeyPress::returnKey)) && h.panel.overlay().isPopoverShowing(), "Enter opens");
            h.panel.overlay().hidePopover();
            expect (field->keyPressed (juce::KeyPress (juce::KeyPress::downKey)) && h.panel.overlay().isPopoverShowing(), "Down opens");
            h.panel.overlay().hidePopover();
            expect (field->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)) && h.panel.overlay().isPopoverShowing(), "Space opens");
            h.panel.overlay().hidePopover();
        }

        beginTest ("requiredPassesOnChosenDate");
        {
            FmHarness h;
            h.panel.push ("root = Form(\"f\", Buttons([Button(\"Send\", @ToAssistant(\"go\"))]), [fc])\n"
                          "fc = FormControl(\"When\", dp)\n"
                          "dp = DatePicker(\"when\", \"single\", {required: true})\n");
            h.panel.flushForTesting();
            h.panel.end();
            h.panel.flushForTesting();
            fmClick (h, h.at ("root/buttons/buttons/0"));
            expectEquals ((int) h.events.size(), 0, "required and empty: Send is stopped");
            expectEquals (fmHint (h.at ("fc")), juce::String ("This field is required"), "with the rule's message");

            auto* v = dpView (h);

            if (v != nullptr)
            {
                dpPress (*h.at ("dp"), { 10, 10 });

                if (auto* cal = v->calendar())
                {
                    cal->setFocusDay ({ 2026, 3, 1 });
                    dpClickDay (*cal, { 2026, 3, 4 });
                }

                fmClick (h, h.at ("root/buttons/buttons/0"));
                expectEquals ((int) h.events.size(), 1, "a chosen date passes required");
            }
        }

        beginTest ("valueAndOpenPopoverSurvive1000Reparses");
        {
            FmHarness h;
            h.load (dpProgram);
            auto* v = dpView (h);

            expect (v != nullptr, "the DatePicker exists");

            if (v != nullptr)
            {
                auto* field = h.at ("dp");
                dpPress (*field, { 10, 10 });
                auto* cal = v->calendar();
                expect (cal != nullptr, "a click opens the calendar");

                if (cal != nullptr)
                {
                    dpClickDay (*cal, { 2026, 3, 21 });
                    cal->setFocusDay ({ 2026, 3, 21 });
                    bool steady = true;

                    for (int i = 0; i < 1000; ++i)
                    {
                        h.panel.push (dpProgram);
                        h.panel.end();
                        h.panel.flushForTesting();
                        steady = steady && h.at ("dp") == field && v->calendar() == cal && h.panel.overlay().popoverContent() == cal
                                 && dpSame (cal->focusDay(), 2026, 3, 21) && v->shownText() == "Mar 21, 2026";
                    }

                    expect (steady, "same field, same open Calendar, same focus day and text on every re-parse");
                    expectEquals (dpStored (h).toString(), juce::String ("2026-03-21"), "the picked value is not reset by the program's literal");
                }
            }
        }

        beginTest ("heldWhileStatementOpen");
        {
            FmHarness h;
            h.panel.push ("root = Stack([dp])\ndp = DatePicker(\"when\", \"single\"");
            h.panel.flushForTesting();
            auto* v = dpView (h);
            expect (v != nullptr, "the half-written statement already has a component");

            if (v != nullptr)
            {
                dpPress (*h.at ("dp"), { 10, 10 });

                if (auto* cal = v->calendar())
                {
                    cal->setFocusDay ({ 2026, 5, 1 });
                    dpClickDay (*cal, { 2026, 5, 6 });
                }

                expectEquals (v->shownText(), juce::String ("May 6, 2026"), "the pick shows at once");
                expect (h.formState ({})["when"].isVoid(), "but nothing is written while the statement is open");
                h.panel.push (")\n");
                h.panel.end();
                h.panel.flushForTesting();
                expectEquals (dpStored (h).toString(), juce::String ("2026-05-06"), "written once, when the statement closes");
            }
        }

        beginTest ("editableTableDateCellOpensPopover");
        {
            FmHarness h;
            h.load (openui::ettest::etRoster);
            auto* table = openui::ettest::etView (h.at ("tbl"));
            auto& host = h.panel.overlay();
            expect (table != nullptr, "EditableTable exists");

            if (table != nullptr)
            {
                table->clickCell (0, 2);
                expect (table->pressKey (juce::KeyPress (juce::KeyPress::returnKey)), "Enter on a selected date cell edits it");
                auto* cal = dynamic_cast<Calendar*> (host.popoverContent());
                expect (cal != nullptr, "and opens the calendar");

                if (cal != nullptr)
                {
                    expect (dpSame (cal->focusDay(), 2024, 1, 15), "on the cell's date");
                    dpClickDay (*cal, { 2024, 1, 20 });
                    expectEquals (table->cellText (0, 2), juce::String ("2024-01-20"), "a pick writes the cell");
                    expect (! host.isPopoverShowing() && ! table->isEditing(), "and closes the popover and the edit");
                    expectEquals (table->changedCells(), 1, "as one edit");
                }

                table->clickCell (1, 2);
                table->pressKey (juce::KeyPress (juce::KeyPress::returnKey));
                expect (host.isPopoverShowing(), "open again on another cell");
                h.panel.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
                expect (! host.isPopoverShowing() && ! table->isEditing(), "Escape closes the popover and cancels the edit");
                expectEquals (table->cellText (1, 2), juce::String ("2024-03-02"), "the cell is unchanged");
            }
        }

        beginTest ("noRuntimeValueSurvivesReparse");   // R10: a pick stands until the program's own value changes
        {
            FmHarness h;
            auto registry = fmRegistry();
            const auto* def = registry.find ("DatePicker", registry.librarySpec());
            expect (def != nullptr, "registered");

            if (def != nullptr)
            {
                render::PanelServices services;   // before the field: services outlive the components that read them (R11 rule 5)
                services.overlay = &h.panel.overlay();
                auto field = def->create();
                render::RenderContext ctx;
                ctx.services = &services;
                const auto props = [] (const char* value)
                {
                    auto* o = new juce::DynamicObject();
                    o->setProperty ("name", "when");
                    o->setProperty ("value", value);
                    return render::ComponentProps { juce::var (o), {} };
                };

                field->update (props ("2026-03-07"), ctx);
                field->setSize (300, 36);
                auto* view = dynamic_cast<DatePickerView*> (field.get());
                view->openCalendar();
                expect (view->calendar() != nullptr, "opens");

                if (auto* cal = view->calendar())
                {
                    dpClickDay (*cal, { 2026, 3, 15 });
                    field->update (props ("2026-03-07"), ctx);
                    expectEquals (view->shownText(), juce::String ("Mar 15, 2026"), "a re-parse with the same literal keeps the pick");
                    field->update (props ("2026-04-01"), ctx);
                    expectEquals (view->shownText(), juce::String ("Apr 1, 2026"), "a changed literal is the program's new value");
                }

                view->closeCalendar();
            }
        }

        beginTest ("noRuntimeRangeValueSurvivesReparse");   // an object literal is a fresh juce::var each re-parse: compare by content
        {
            FmHarness h;
            auto registry = fmRegistry();
            const auto* def = registry.find ("DatePicker", registry.librarySpec());
            expect (def != nullptr, "registered");

            if (def != nullptr)
            {
                render::PanelServices services;   // before the field: services outlive the components that read them (R11 rule 5)
                services.overlay = &h.panel.overlay();
                auto field = def->create();
                render::RenderContext ctx;
                ctx.services = &services;
                const auto props = [] (const juce::String& from, const juce::String& to)
                {
                    auto* o = new juce::DynamicObject();
                    o->setProperty ("name", "span");
                    o->setProperty ("mode", "range");
                    auto* v = new juce::DynamicObject();
                    v->setProperty ("from", from);
                    v->setProperty ("to", to);
                    o->setProperty ("value", juce::var (v));
                    return render::ComponentProps { juce::var (o), {} };
                };

                field->update (props ("2026-03-01", "2026-03-05"), ctx);
                field->setSize (300, 36);
                auto* view = dynamic_cast<DatePickerView*> (field.get());
                view->openCalendar();
                auto* cal = view->calendar();
                expect (cal != nullptr, "opens");

                if (cal != nullptr)
                {
                    cal->setFocusDay ({ 2026, 3, 1 });
                    dpClickDay (*cal, { 2026, 3, 10 });   // the range was complete: a new one starts
                    expectEquals (view->shownText(), juce::String ("Mar 10, 2026"));
                    bool kept = true;

                    for (int i = 0; i < 1000; ++i)
                    {
                        field->update (props ("2026-03-01", "2026-03-05"), ctx);   // a new object each time, same content
                        kept = kept && view->shownText() == "Mar 10, 2026";
                    }

                    expect (kept, "an unchanged range literal never overwrites the pick");
                    field->update (props ("2026-04-01", "2026-04-09"), ctx);
                    expectEquals (view->shownText(), juce::String ("Apr 1, 2026 - Apr 9, 2026"), "a changed range literal is the program's new value");
                }

                view->closeCalendar();
            }
        }

        beginTest ("rightClickOnADayDoesNotPick");
        {
            Calendar cal (false);
            int picks = 0;
            cal.onPick = [&] (Ymd) { ++picks; };
            cal.setFocusDay ({ 2026, 3, 1 });
            dpPress (cal, cal.cellBounds ({ 2026, 3, 9 }).getCentre(), juce::ModifierKeys::rightButtonModifier);
            expectEquals (picks, 0, "a popup-menu click is not a pick");
            dpClickDay (cal, { 2026, 3, 9 });
            expectEquals (picks, 1, "a left click is");
        }

        beginTest ("todayRingIsNeutralNotTheLiveAccent");
        {
            Calendar cal (false);
            struct PinToday { PinToday() { overrideToday (Ymd { 2026, 6, 15 }); } ~PinToday() { overrideToday (std::nullopt); } } pin;   // a fixed date: a run across midnight must not move today
            cal.setFocusDay (todayYmd());
            cal.setSelection (std::nullopt, std::nullopt);
            expect (dpPaintedPixels (cal) > 0, "paints");
            expectEquals (dpColouredPixels (cal), 0, "the accent is for what is live or just changed (decision 008), so today's ring is grey");
        }

        beginTest ("monthAndYearDropDownsMoveTheView");
        {
            Calendar cal (false);
            cal.setFocusDay ({ 2026, 3, 31 });
            cal.monthBox().setSelectedId (5, juce::sendNotificationSync);
            expect (dpSame (cal.focusDay(), 2026, 5, 31), "month menu: May keeps the 31st");
            cal.monthBox().setSelectedId (2, juce::sendNotificationSync);
            expect (dpSame (cal.focusDay(), 2026, 2, 28), "February takes its last day");
            cal.yearBox().setSelectedId (2028 - 1899, juce::sendNotificationSync);
            expect (dpSame (cal.focusDay(), 2028, 2, 28), "year menu: 2028");
            cal.yearBox().setSelectedId (1, juce::sendNotificationSync);
            expect (dpSame (cal.focusDay(), 1900, 2, 28), "year menu: 1900, the window's start");
            cal.monthBox().setSelectedId (0, juce::sendNotificationSync);   // no selection: month id 0 must never reach DateModel
            cal.yearBox().setSelectedId (0, juce::sendNotificationSync);
            expect (dpSame (cal.focusDay(), 1900, 2, 28), "an empty menu moves nothing");
            expectEquals (cal.cellBounds ({ 1900, 2, 28 }).isEmpty() ? 1 : 0, 0, "and the grid still draws that month");
        }

        beginTest ("rangeHeldWhileStatementOpen");
        {
            FmHarness h;
            h.panel.push ("root = Stack([dp])\ndp = DatePicker(\"span\", \"range\"");
            h.panel.flushForTesting();
            auto* v = dpView (h);
            expect (v != nullptr, "the half-written range statement has a component");

            if (v != nullptr)
            {
                dpPress (*h.at ("dp"), { 10, 10 });
                auto* cal = v->calendar();
                expect (cal != nullptr, "opens");

                if (cal != nullptr)
                {
                    cal->setFocusDay ({ 2026, 5, 1 });
                    dpClickDay (*cal, { 2026, 5, 6 });
                    expectEquals (v->shownText(), juce::String ("May 6, 2026"), "the first click shows at once");
                    dpClickDay (*cal, { 2026, 5, 9 });
                    expectEquals (v->shownText(), juce::String ("May 6, 2026 - May 9, 2026"), "and so does the second");
                    expect (h.formState ({})["span"].isVoid(), "nothing is written while the statement is open");
                    h.panel.push (")\n");
                    h.panel.end();
                    h.panel.flushForTesting();
                    expectEquals (dpStored (h, "span")["from"].toString(), juce::String ("2026-05-06"), "from is written when it closes");
                    expectEquals (dpStored (h, "span")["to"].toString(), juce::String ("2026-05-09"), "and to");
                }
            }
        }

        beginTest ("editableTableDateCellKeysClicksAndTeardown");
        {
            using namespace openui::ettest;
            FmHarness h;
            h.load (etRoster);
            auto* table = etView (h.at ("tbl"));
            auto& host = h.panel.overlay();
            expect (table != nullptr, "EditableTable exists");

            if (table != nullptr)
            {
                table->clickCell (0, 2);
                expect (table->pressKey (juce::KeyPress (juce::KeyPress::F2Key)) && dynamic_cast<Calendar*> (host.popoverContent()) != nullptr, "F2 opens the calendar");
                dpClickHost (host, { 2, 2 });   // the scrim: an outside click
                expect (! host.isPopoverShowing() && ! table->isEditing(), "a click outside closes it and cancels the edit");
                expectEquals (table->cellText (0, 2), juce::String ("2024-01-15"), "the cell is unchanged");

                table->clickCell (0, 2);
                table->pressKey (juce::KeyPress ('x', juce::ModifierKeys(), 'x'));
                expect (table->isEditing() && ! host.isPopoverShowing(), "typing starts a plain text edit with no calendar");
                h.panel.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));

                if (auto* box = etBox (*h.at ("tbl")); box != nullptr && box->getComponentForRowNumber (1) != nullptr)
                {
                    etClick (*box, 1, 2, 10);   // select
                    etClick (*box, 1, 2, 10);   // a second real click edits, and opens the calendar
                    expect (dynamic_cast<Calendar*> (host.popoverContent()) != nullptr, "a real click on a selected date cell opens the calendar");
                }
                else
                {
                    expect (false, "the table's row components exist for a real click");
                }

                table->clickCell (0, 2);
                table->pressKey (juce::KeyPress (juce::KeyPress::returnKey));
                expect (host.isPopoverShowing(), "open for the teardown check");
            }

            h.load ("root = Stack([other])\nother = Input(\"other\")\n");
            fmPump();
            expect (! host.isPopoverShowing(), "the table went, so did its calendar");
        }

        beginTest ("editableTableDateCellWithoutAnOverlayHost");
        {
            auto registry = fmRegistry();
            const auto* def = registry.find ("EditableTable", registry.librarySpec());
            expect (def != nullptr, "registered");

            if (def != nullptr)
            {
                for (const bool withServices : { false, true })
                {
                    render::PanelServices none;   // an overlay that is already gone; before the table, which outlives it otherwise
                    auto table = def->create();
                    render::RenderContext ctx;
                    ctx.services = withServices ? &none : nullptr;
                    auto* props = new juce::DynamicObject();
                    props->setProperty ("name", "roster");
                    props->setProperty ("columns", juce::JSON::parse ("[{\"type\":\"date-single\",\"key\":\"start\",\"header\":\"Start\"}]"));
                    props->setProperty ("data", juce::JSON::parse ("[{\"id\":\"1\",\"values\":[\"2024-01-15\"]}]"));
                    table->update ({ juce::var (props), {} }, ctx);
                    table->setSize (400, 200);

                    if (auto* view = openui::ettest::etView (table.get()))
                    {
                        view->clickCell (0, 0);
                        view->pressKey (juce::KeyPress (juce::KeyPress::returnKey));
                        expect (view->isEditing(), "the cell is still a text edit");
                        expect (view->cellEditor() != nullptr && view->cellEditor()->getText() == "2024-01-15", "with its text");
                    }
                    else
                    {
                        expect (false, "the table has a view");
                    }
                }
            }
        }

        beginTest ("overlayGoneIsHandled");
        {
            auto registry = fmRegistry();
            const auto* def = registry.find ("DatePicker", registry.librarySpec());
            expect (def != nullptr, "registered");

            if (def != nullptr)
            {
                for (const bool withServices : { false, true })
                {
                    render::PanelServices none;   // a services struct whose overlay is already gone; before the field (R11 rule 5)
                    auto field = def->create();
                    render::RenderContext ctx;
                    ctx.services = withServices ? &none : nullptr;
                    auto* props = new juce::DynamicObject();
                    props->setProperty ("name", "when");
                    props->setProperty ("value", "2026-03-07");
                    field->update ({ juce::var (props), {} }, ctx);
                    field->setSize (300, 36);
                    expectEquals (dynamic_cast<DatePickerView*> (field.get())->shownText(), juce::String ("Mar 7, 2026"), "the field shows");
                    expect (dpPaintedPixels (*field) > 0, "paints");
                    dpPress (*field, { 10, 10 });
                    field->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
                    expect (! dynamic_cast<DatePickerView*> (field.get())->isCalendarOpen(), "no overlay: no popover");
                }
            }
        }

        beginTest ("destroyedWhileOpenTakesItsPopoverWithIt");
        {
            FmHarness h;
            h.load (dpProgram);
            dpPress (*h.at ("dp"), { 10, 10 });
            expect (h.panel.overlay().isPopoverShowing(), "open");
            h.load ("root = Stack([other])\nother = Input(\"other\")\n");
            fmPump();
            expect (! h.panel.overlay().isPopoverShowing(), "the field went, so did its calendar");
        }

        beginTest ("themeSwitchKeepsCalendarOpen");
        {
            FmHarness h;
            h.load (dpProgram);
            dpPress (*h.at ("dp"), { 10, 10 });
            auto* cal = dpView (h)->calendar();
            const auto before = theme::themeOf (*cal).ground;
            h.panel.setTheme (theme::Theme::dark);
            fmPump();
            expect (dpView (h)->calendar() == cal && h.panel.overlay().isPopoverShowing(), "same open Calendar");
            expect (theme::themeOf (*cal).ground != before, "reading the new tokens");
            expect (dpPaintedPixels (*cal) > 0, "paints");
            h.panel.setTheme (theme::Theme::light);
        }
    }
};

static DatePickerTests datePickerTests;
