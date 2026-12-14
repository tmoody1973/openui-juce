#pragma once

#include "DateModel.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <optional>

namespace openui::render
{
    class OverlayHost;
}

namespace openui::render::cards
{
    /** One month of days, Sunday first, with a month and a year drop-down (1900 to 2100) and no navigation buttons: what the DatePicker
        field and an EditableTable date cell show in the overlay host's popover layer. Cells are 40 px. It owns no value: the owner
        tells it the selection (`setSelection`) and hears picks (`onPick`); it never writes state itself.

        Keys (with the keyboard focus): arrows move the focused day (left and right a day, up and down a week), Page Up and Page Down a
        month (with Shift, a year), Enter and Space pick the focused day. A click on a day focuses and picks it. Everything is clamped to
        1900-01-01 .. 2100-12-31 (DateModel.h).

        `onPick` is called last, with nothing of the Calendar touched afterwards, so its owner may destroy the Calendar from inside it. */
    class Calendar : public juce::Component
    {
    public:
        explicit Calendar (bool rangeMode);

        /** What is selected (paints only; never calls `onPick`). A range paints its days from `from` to `to`; a single value uses `from`. */
        void setSelection (std::optional<Ymd> from, std::optional<Ymd> to);

        /** Focuses `day` and shows its month. */
        void setFocusDay (Ymd day);
        Ymd focusDay() const  { return focus; }

        juce::ComboBox& monthBox()  { return month; }
        juce::ComboBox& yearBox()   { return year; }
        bool isMenuOpen() const     { return month.isPopupActive() || year.isPopupActive(); }

        /** Where `day` is drawn, in this component's coordinates; empty when it is not in the month shown. */
        juce::Rectangle<int> cellBounds (Ymd day) const;

        std::function<void (Ymd)> onPick;

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        bool keyPressed (const juce::KeyPress&) override;
        void focusGained (FocusChangeType) override  { repaint(); }
        void focusLost (FocusChangeType) override    { repaint(); }

        static constexpr int cellSize = 40, padding = 12, headerHeight = 30, weekdayHeight = 22, gap = 8;

    private:
        std::optional<Ymd> dayAt (juce::Point<int>) const;
        juce::Rectangle<int> gridBounds() const;
        void moveFocus (Ymd);
        void syncBoxes();
        void boxChanged();
        void pick (Ymd);

        const bool range;
        juce::ComboBox month, year;
        Ymd focus { 2026, 1, 1 };
        std::optional<Ymd> from, to;
        bool syncing = false;
    };

    /** The one way a Calendar is opened: builds it for `range`, selects `from` and `to`, focuses `from` (or today), and shows it in `host`'s
        popover layer under `anchor`. `onPick` hears days, `onDismiss` Escape and outside clicks. Returns the Calendar the host now owns. `beforeShow` runs on it just before the host takes it (an owner that must
        count it as open while the host moves the focus). */
    Calendar* openCalendarPopover (OverlayHost& host, juce::Component& anchor, bool range, std::optional<Ymd> from, std::optional<Ymd> to,
                                   std::function<void (Ymd)> onPick, std::function<void()> onDismiss,
                                   std::function<void (Calendar&)> beforeShow = {});

    /** Implemented by the DatePicker field, so a test can read and drive it without a mouse. */
    struct DatePickerView
    {
        virtual ~DatePickerView() = default;
        virtual void openCalendar() = 0;     // what a click on the field does while it is closed
        virtual void closeCalendar() = 0;
        virtual bool isCalendarOpen() const = 0;
        virtual Calendar* calendar() const = 0;   // the open popover content, or null
        virtual juce::String shownText() const = 0;   // the field's text
    };
}
