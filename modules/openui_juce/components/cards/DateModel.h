#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <optional>

namespace openui::render::cards
{
    /** A calendar date in the proleptic Gregorian calendar. Plain values, no time zone: the DatePicker deals in days only. */
    struct Ymd
    {
        int y, m, d;
    };

    /** One integer per day that sorts and compares like the date: y * 10000 + m * 100 + d. */
    constexpr int dayKey (Ymd d)  { return d.y * 10000 + d.m * 100 + d.d; }

    /** The selectable window, matching the reference (Jan 1900 to Dec 2100). */
    constexpr int dateYearMin = 1900;
    constexpr int dateYearMax = 2100;

    /** Strictly "YYYY-MM-DD" (digits only, 10 characters) naming a real calendar date from 1900-01-01 to 2100-12-31; anything else is none. */
    std::optional<Ymd> parseIsoDate (const juce::String&);

    juce::String formatIsoDate (Ymd);   // "2026-03-07"
    juce::String formatDisplay (Ymd);   // "Mar 7, 2026" (MMM d, yyyy, English month names)

    /** The text in a DatePicker's field. A single value is a "YYYY-MM-DD" string; a range value is an object `{from, to}` of two such strings
        (the reference's `{from, to}` DateRange shape, serialised as ISO text). Anything unparseable or out of range counts as unset.
        Single: unset gives "Select a date". Range: no `from` gives "Select a range"; `from` alone, or `from == to`, gives one date; else "A - B". */
    juce::String fieldText (const juce::var& value, bool range);

    /** The 42 cells (6 rows of 7, Sunday first) of one month; cells outside the month are none. */
    std::array<std::optional<Ymd>, 42> monthGrid (int year, int month);

    /** Keyboard moves, clamped to 1900-01-01 .. 2100-12-31. moveMonth keeps the day of month where the target month has it, else that month's last day. */
    Ymd moveDay (Ymd, int days);
    Ymd moveMonth (Ymd, int months);

    /** Today from the system clock, clamped to the selectable window. The one place the clock is read: a test pins it with
        `overrideToday` so a run across midnight cannot compare two different days; `nullopt` gives the clock back. */
    Ymd todayYmd();
    void overrideToday (std::optional<Ymd>);
}
