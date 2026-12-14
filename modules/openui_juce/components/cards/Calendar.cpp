#include "Calendar.h"
#include "../../theme/Theme.h"
#include "../../render/OverlayHost.h"
#include "../Shared.h"

namespace openui::render::cards
{
    namespace
    {
        constexpr int calCols = 7, calRows = 6, calYearBase = dateYearMin - 1;   // year combo id = year - calYearBase

        const char* const calMonthNames[12] = { "January", "February", "March", "April", "May", "June", "July", "August",
                                                "September", "October", "November", "December" };
        const char* const calWeekdayLetters[7] = { "S", "M", "T", "W", "T", "F", "S" };
    }

    Calendar::Calendar (bool rangeMode) : range (rangeMode)
    {
        setWantsKeyboardFocus (true);

        for (int m = 0; m < 12; ++m)
            month.addItem (calMonthNames[m], m + 1);

        for (int y = dateYearMin; y <= dateYearMax; ++y)
            year.addItem (juce::String (y), y - calYearBase);

        month.onChange = [this] { boxChanged(); };
        year.onChange = [this] { boxChanged(); };
        addAndMakeVisible (month);
        addAndMakeVisible (year);
        syncBoxes();

        setSize (calCols * cellSize + 2 * padding, padding + headerHeight + gap + weekdayHeight + calRows * cellSize + padding);
    }

    void Calendar::setSelection (std::optional<Ymd> f, std::optional<Ymd> t)
    {
        from = f;
        to = range && f ? t : std::nullopt;
        repaint();
    }

    void Calendar::setFocusDay (Ymd day)
    {
        moveFocus (moveDay (day, 0));   // moveDay clamps to the selectable window
    }

    void Calendar::moveFocus (Ymd day)
    {
        focus = day;
        syncBoxes();
        repaint();
    }

    void Calendar::syncBoxes()
    {
        const juce::ScopedValueSetter<bool> guard (syncing, true);
        month.setSelectedId (juce::jlimit (1, 12, focus.m), juce::dontSendNotification);
        year.setSelectedId (focus.y - calYearBase, juce::dontSendNotification);
    }

    void Calendar::boxChanged()
    {
        const auto monthId = month.getSelectedId(), yearId = year.getSelectedId();

        if (syncing || monthId < 1 || monthId > 12 || yearId < 1)   // never hand DateModel a month it has no days for
            return;

        const auto newYear = juce::jlimit (dateYearMin, dateYearMax, yearId + calYearBase);
        moveFocus (moveMonth (focus, (newYear - focus.y) * 12 + (monthId - focus.m)));
    }

    juce::Rectangle<int> Calendar::gridBounds() const
    {
        return { padding, padding + headerHeight + gap + weekdayHeight, calCols * cellSize, calRows * cellSize };
    }

    juce::Rectangle<int> Calendar::cellBounds (Ymd day) const
    {
        if (day.y != focus.y || day.m != focus.m)
            return {};

        const auto cells = monthGrid (focus.y, focus.m);

        for (size_t i = 0; i < cells.size(); ++i)
            if (cells[i] && dayKey (*cells[i]) == dayKey (day))
                return { gridBounds().getX() + (int) (i % calCols) * cellSize, gridBounds().getY() + (int) (i / calCols) * cellSize,
                         cellSize, cellSize };

        return {};
    }

    std::optional<Ymd> Calendar::dayAt (juce::Point<int> p) const
    {
        const auto grid = gridBounds();

        if (! grid.contains (p))
            return std::nullopt;

        const auto index = (size_t) ((p.y - grid.getY()) / cellSize * calCols + (p.x - grid.getX()) / cellSize);
        return monthGrid (focus.y, focus.m)[index];
    }

    void Calendar::pick (Ymd day)
    {
        auto callback = onPick;   // a copy: the owner may destroy this Calendar from inside it, so nothing of it is touched afterwards

        if (callback)
            callback (day);
    }

    void Calendar::mouseDown (const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
            return;   // a right or ctrl click is not a pick

        const auto day = dayAt (e.getPosition());

        if (! day)
            return;

        if (isShowing())
            grabKeyboardFocus();

        moveFocus (*day);
        pick (*day);
    }

    bool Calendar::keyPressed (const juce::KeyPress& key)
    {
        const auto code = key.getKeyCode();
        const auto shift = key.getModifiers().isShiftDown();

        if (code == juce::KeyPress::leftKey)       { moveFocus (moveDay (focus, -1)); return true; }
        if (code == juce::KeyPress::rightKey)      { moveFocus (moveDay (focus, 1)); return true; }
        if (code == juce::KeyPress::upKey)         { moveFocus (moveDay (focus, -7)); return true; }
        if (code == juce::KeyPress::downKey)       { moveFocus (moveDay (focus, 7)); return true; }
        if (code == juce::KeyPress::pageUpKey)     { moveFocus (moveMonth (focus, shift ? -12 : -1)); return true; }
        if (code == juce::KeyPress::pageDownKey)   { moveFocus (moveMonth (focus, shift ? 12 : 1)); return true; }

        if (code == juce::KeyPress::returnKey || code == juce::KeyPress::spaceKey)
        {
            pick (focus);
            return true;
        }

        return false;   // Escape belongs to the overlay host
    }

    void Calendar::resized()
    {
        auto row = getLocalBounds().reduced (padding, 0).withTrimmedTop (padding).removeFromTop (headerHeight);
        month.setBounds (row.removeFromLeft (row.getWidth() * 3 / 5 - 3));
        row.removeFromLeft (6);
        year.setBounds (row);
    }

    void Calendar::paint (juce::Graphics& g)
    {
        const auto& t = theme::themeOf (*this);   // read here, never cached: a theme switch reaches an open calendar
        const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (t.panel);
        g.fillRoundedRectangle (bounds, t.radiusMedium);
        g.setColour (t.border);
        g.drawRoundedRectangle (bounds, t.radiusMedium, 1.0f);

        g.setColour (theme::secondaryInkOf (*this));
        g.setFont (textFontFor (textBodySm));

        for (int c = 0; c < calCols; ++c)
            g.drawText (calWeekdayLetters[c], padding + c * cellSize, padding + headerHeight + gap, cellSize, weekdayHeight,
                        juce::Justification::centred);

        const auto today = dayKey (todayYmd());
        const auto fromKey = from ? dayKey (*from) : 0;
        const auto toKey = to ? dayKey (*to) : 0;
        const auto hasFocus = hasKeyboardFocus (false);
        const auto cells = monthGrid (focus.y, focus.m);
        g.setFont (textFontFor (textBodyDefault));

        for (size_t i = 0; i < cells.size(); ++i)
        {
            if (! cells[i])
                continue;

            const auto day = *cells[i];
            const auto key = dayKey (day);
            const auto cell = cellBounds (day).toFloat().reduced (2.0f);
            const auto selected = key == fromKey || (to && key == toKey);
            const auto inside = from && to && fromKey < toKey && key > fromKey && key < toKey;

            if (inside)   // a tint, plus lines above and below, so high contrast does not rely on the tint
            {
                g.setColour (t.selection.withAlpha (0.35f));
                g.fillRoundedRectangle (cell, t.radiusMedium);
                g.setColour (t.border);
                g.drawLine (cell.getX(), cell.getY(), cell.getRight(), cell.getY());
                g.drawLine (cell.getX(), cell.getBottom(), cell.getRight(), cell.getBottom());
            }

            if (selected)
            {
                g.setColour (t.primary);
                g.fillRoundedRectangle (cell, t.radiusMedium);
                g.setColour (t.ink);
                g.drawRoundedRectangle (cell.reduced (1.0f), t.radiusMedium, 1.5f);
            }
            else if (key == today)
            {
                g.setColour (t.secondaryInk);   // neutral: the accent is for what is live or just changed (Ruling 7)
                g.drawRoundedRectangle (cell, t.radiusMedium, 1.5f);
            }

            if (hasFocus && key == dayKey (focus))
            {
                g.setColour (t.focus);
                g.drawRoundedRectangle (cell.expanded (1.0f), t.radiusMedium, t.focusWidth);
            }

            g.setColour (selected ? t.onPrimary : t.ink);
            g.drawText (juce::String (day.d), cell.toNearestInt(), juce::Justification::centred);
        }
    }

    Calendar* openCalendarPopover (OverlayHost& host, juce::Component& anchor, bool range, std::optional<Ymd> from, std::optional<Ymd> to,
                                   std::function<void (Ymd)> onPick, std::function<void()> onDismiss,
                                   std::function<void (Calendar&)> beforeShow)
    {
        auto calendar = std::make_unique<Calendar> (range);
        calendar->setSelection (from, to);
        calendar->setFocusDay (from ? *from : todayYmd());
        calendar->onPick = std::move (onPick);
        auto* shown = calendar.get();

        if (beforeShow)
            beforeShow (*shown);

        host.showPopover (std::move (calendar), anchor, std::move (onDismiss));
        return shown;
    }
}
