#include <openui_juce/openui_juce.h>
#include <openui_juce/components/cards/DateModel.h>

using namespace openui::render::cards;

// Milestone 5, task 3.2: the pure date logic under the DatePicker (no GUI). Review Focus 4: a date outside 1900 to 2100 shows as unset.

namespace
{
    bool same (const Ymd& a, int y, int m, int d) { return a.y == y && a.m == m && a.d == d; }

    juce::var rangeVar (const juce::String& from, const juce::String& to)
    {
        auto* o = new juce::DynamicObject();
        if (from.isNotEmpty()) o->setProperty ("from", from);
        if (to.isNotEmpty()) o->setProperty ("to", to);
        return juce::var (o);
    }
}

struct DateModelTests : public juce::UnitTest
{
    DateModelTests() : juce::UnitTest ("DateModel", "render") {}

    void runTest() override
    {
        beginTest ("leapYearsAndMonthEnds");
        {
            expect (parseIsoDate ("2024-02-29").has_value(), "2024 is leap");
            expect (! parseIsoDate ("2023-02-29").has_value(), "2023 is not");
            expect (! parseIsoDate ("1900-02-29").has_value(), "1900 is not (century)");
            expect (parseIsoDate ("2000-02-29").has_value(), "2000 is (400 rule)");
            expect (! parseIsoDate ("2100-02-29").has_value(), "2100 is not");
            expect (parseIsoDate ("2026-04-30").has_value() && ! parseIsoDate ("2026-04-31").has_value(), "April has 30");
            expect (parseIsoDate ("2026-12-31").has_value() && parseIsoDate ("1900-01-01").has_value() && parseIsoDate ("2100-12-31").has_value(), "ends");
            expect (same (*parseIsoDate ("2026-12-13"), 2026, 12, 13), "fields");
        }

        beginTest ("outOfRangeValueIsUnset");
        {
            expect (! parseIsoDate ("1850-01-01").has_value(), "1850 parses to none");
            expect (! parseIsoDate ("2101-01-01").has_value(), "2101 parses to none");
            expect (! parseIsoDate ("1899-12-31").has_value() && ! parseIsoDate ("2101-01-00").has_value(), "just outside");
            expectEquals (fieldText (juce::var ("1850-01-01"), false), juce::String ("Select a date"));
            expectEquals (fieldText (juce::var ("2101-01-01"), false), juce::String ("Select a date"));
            expectEquals (fieldText (rangeVar ("1850-01-01", "2026-01-01"), true), juce::String ("Select a range"));
        }

        beginTest ("malformedStrings");
        {
            for (auto* s : { "", "2026", "2026-1-1", "2026-01-1", "26-01-01", "2026/01/01", "2026-13-01", "2026-00-10", "2026-01-32",
                             "2026-01-00", "abcd-ef-gh", " 2026-01-01", "2026-01-01 ", "2026-01-011", "+026-01-01", "2026-01-01T00:00" })
                expect (! parseIsoDate (s).has_value(), juce::String ("rejects \"") + s + "\"");
        }

        beginTest ("formatting");
        {
            expectEquals (formatIsoDate ({ 2026, 3, 7 }), juce::String ("2026-03-07"));
            expectEquals (formatIsoDate ({ 1900, 1, 1 }), juce::String ("1900-01-01"));
            expectEquals (formatDisplay ({ 2026, 12, 13 }), juce::String ("Dec 13, 2026"));
            expectEquals (formatDisplay ({ 1900, 1, 1 }), juce::String ("Jan 1, 1900"));
            expectEquals (formatDisplay ({ 2100, 9, 30 }), juce::String ("Sep 30, 2100"));
        }

        beginTest ("fieldText");
        {
            expectEquals (fieldText (juce::var(), false), juce::String ("Select a date"));
            expectEquals (fieldText (juce::var (""), false), juce::String ("Select a date"));
            expectEquals (fieldText (juce::var ("2026-12-13"), false), juce::String ("Dec 13, 2026"));
            expectEquals (fieldText (juce::var ("nonsense"), false), juce::String ("Select a date"));
            expectEquals (fieldText (juce::var(), true), juce::String ("Select a range"));
            expectEquals (fieldText (rangeVar ({}, "2026-01-05"), true), juce::String ("Select a range"));
            expectEquals (fieldText (rangeVar ("2026-01-05", {}), true), juce::String ("Jan 5, 2026"));
            expectEquals (fieldText (rangeVar ("2026-01-05", "2026-01-05"), true), juce::String ("Jan 5, 2026"));
            expectEquals (fieldText (rangeVar ("2026-01-05", "2026-02-09"), true), juce::String ("Jan 5, 2026 - Feb 9, 2026"));
        }

        beginTest ("monthGridFeb2026");
        {
            const auto g = monthGrid (2026, 2);   // Feb 1 2026 is a Sunday: cell 0
            expect (g[0].has_value() && same (*g[0], 2026, 2, 1), "starts in the first cell");
            expect (g[27].has_value() && same (*g[27], 2026, 2, 28), "28 days");
            expect (! g[28].has_value() && ! g[41].has_value(), "the rest is empty");
            int n = 0;
            for (auto& c : g) n += c.has_value() ? 1 : 0;
            expectEquals (n, 28);
        }

        beginTest ("monthGridJan1900");
        {
            const auto g = monthGrid (1900, 1);   // Jan 1 1900 was a Monday: cell 1
            expect (! g[0].has_value(), "Sunday before is empty");
            expect (g[1].has_value() && same (*g[1], 1900, 1, 1), "Monday first");
            expect (g[31].has_value() && same (*g[31], 1900, 1, 31), "31 days");
            expect (! g[32].has_value(), "then empty");
        }

        beginTest ("monthGridLongMonthNeedsSixRows");
        {
            const auto g = monthGrid (2026, 8);   // Aug 1 2026 is a Saturday: 6 + 31 = 37 cells used
            expect (g[6].has_value() && same (*g[6], 2026, 8, 1), "Saturday");
            expect (g[36].has_value() && same (*g[36], 2026, 8, 31), "last");
            expect (! g[37].has_value(), "tail empty");
        }

        beginTest ("keyboardMoves");
        {
            expect (same (moveDay ({ 2026, 1, 31 }, 1), 2026, 2, 1), "day across a month");
            expect (same (moveDay ({ 2026, 1, 1 }, -1), 2025, 12, 31), "back across a year");
            expect (same (moveDay ({ 2024, 2, 28 }, 2), 2024, 3, 1), "leap February has 29 days");
            expect (same (moveDay ({ 2026, 3, 10 }, 7), 2026, 3, 17), "a week");
            expect (same (moveMonth ({ 2026, 1, 31 }, 1), 2026, 2, 28), "Jan 31 + 1 month is Feb 28");
            expect (same (moveMonth ({ 2024, 1, 31 }, 1), 2024, 2, 29), "or Feb 29 in a leap year");
            expect (same (moveMonth ({ 2026, 3, 15 }, -3), 2025, 12, 15), "months back across a year");
            expect (same (moveMonth ({ 2026, 12, 13 }, 1), 2027, 1, 13), "forward across a year");
            expect (same (moveMonth ({ 2026, 5, 31 }, 12), 2027, 5, 31), "a year of months");
        }

        beginTest ("movesClampToTheRangeEnds");
        {
            expect (same (moveDay ({ 1900, 1, 1 }, -1), 1900, 1, 1), "day clamps at the start");
            expect (same (moveDay ({ 2100, 12, 31 }, 1), 2100, 12, 31), "day clamps at the end");
            expect (same (moveDay ({ 1900, 1, 3 }, -1000), 1900, 1, 1), "far past the start");
            expect (same (moveDay ({ 2100, 12, 1 }, 100000), 2100, 12, 31), "far past the end");
            expect (same (moveMonth ({ 1900, 1, 15 }, -1), 1900, 1, 15), "month clamps at the start, day kept");
            expect (same (moveMonth ({ 2100, 12, 31 }, 1), 2100, 12, 31), "month clamps at the end");
            expect (same (moveMonth ({ 2100, 11, 30 }, 5), 2100, 12, 30), "partly past the end");
        }

        beginTest ("monthOutsideOneToTwelveIsClamped (3.2 carry-over: no out-of-bounds read)");
        {
            const auto cellsEqual = [] (const auto& a, const auto& b)
            {
                for (size_t i = 0; i < a.size(); ++i)
                    if (a[i].has_value() != b[i].has_value() || (a[i] && formatIsoDate (*a[i]) != formatIsoDate (*b[i])))
                        return false;

                return true;
            };

            expect (cellsEqual (monthGrid (2026, 0), monthGrid (2026, 1)), "month 0 reads as January");
            expect (cellsEqual (monthGrid (2026, 13), monthGrid (2026, 12)), "month 13 reads as December");
            expect (cellsEqual (monthGrid (2026, -5), monthGrid (2026, 1)), "a negative month reads as January");
            expect (same (moveMonth ({ 2026, 0, 31 }, 0), 2026, 1, 31), "a day in month 0 moves as January");
            expect (same (moveMonth ({ 2026, 14, 31 }, 0), 2026, 12, 31), "and month 14 as December");
            expectEquals (formatDisplay ({ 2026, 13, 1 }), juce::String ("Dec 1, 2026"), "the display clamps too");
        }

        beginTest ("fieldTextAgreesWithRuling2");
        {
            expectEquals (fieldText (rangeVar ("2026-03-20", "2026-03-05"), true), juce::String ("Mar 20, 2026 - Mar 5, 2026"), "from after to is shown as written");
            expectEquals (fieldText (rangeVar ("2026-03-20", "not a date"), true), juce::String ("Mar 20, 2026"), "a valid from with an invalid to shows one date");
            expectEquals (fieldText (rangeVar ("2026-03-20", "2101-01-01"), true), juce::String ("Mar 20, 2026"), "or an out-of-range to");
            expectEquals (fieldText (rangeVar ("", "2026-03-05"), true), juce::String ("Select a range"), "a valid to alone is unset");
            expectEquals (fieldText (rangeVar ("2026-03-20", "2026-03-20"), true), juce::String ("Mar 20, 2026"), "from equal to shows one date");
            expectEquals (fieldText (juce::var ("2026-03-20"), true), juce::String ("Select a range"), "a string in range mode is unset");
            expectEquals (fieldText (rangeVar ("2026-03-20", "2026-03-22"), false), juce::String ("Select a date"), "an object in single mode is unset");
            expectEquals (fieldText (juce::var(), false), juce::String ("Select a date"), "void is unset");
            expectEquals (fieldText (juce::var(), true), juce::String ("Select a range"), "void range is unset");
        }
    }
};

static DateModelTests dateModelTests;
