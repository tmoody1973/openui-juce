#include "DateModel.h"

// Pure date logic under the DatePicker (Milestone 5, task 3.2). No GUI. Day arithmetic uses days since 1970-01-01 (Howard Hinnant's civil-date
// algorithms) so moves across months, years and leap days are one integer addition.

namespace openui::render::cards
{
    namespace
    {
        constexpr int dmMinDays = -25567;   // 1900-01-01 relative to 1970-01-01
        constexpr int dmMaxDays = 47846;   // 2100-12-31

        bool dmIsLeap (int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

        int dmDaysIn (int y, int m)
        {
            static constexpr int days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
            m = juce::jlimit (1, 12, m);   // a month outside 1..12 must never index days[]
            return m == 2 && dmIsLeap (y) ? 29 : days[m - 1];
        }

        int dmToDays (Ymd v)
        {
            const int y = v.m <= 2 ? v.y - 1 : v.y;
            const int era = (y >= 0 ? y : y - 399) / 400;
            const int yoe = y - era * 400;
            const int doy = (153 * (v.m + (v.m > 2 ? -3 : 9)) + 2) / 5 + v.d - 1;
            const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
            return era * 146097 + doe - 719468;
        }

        Ymd dmFromDays (int z)
        {
            z += 719468;
            const int era = (z >= 0 ? z : z - 146096) / 146097;
            const int doe = z - era * 146097;
            const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
            const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
            const int mp = (5 * doy + 2) / 153;
            const int d = doy - (153 * mp + 2) / 5 + 1;
            const int m = mp < 10 ? mp + 3 : mp - 9;
            return { yoe + era * 400 + (m <= 2 ? 1 : 0), m, d };
        }

        bool dmInRange (Ymd v) { const int z = dmToDays (v); return z >= dmMinDays && z <= dmMaxDays; }

        // Digits only at the given positions of a 10-character string; juce's getIntValue would accept signs and spaces.
        std::optional<int> dmDigits (const juce::String& s, int from, int count)
        {
            int n = 0;
            for (int i = from; i < from + count; ++i)
            {
                const auto c = s[i];
                if (c < '0' || c > '9') return std::nullopt;
                n = n * 10 + int (c - '0');
            }
            return n;
        }

        std::optional<Ymd> dmFromVar (const juce::var& v)
        {
            return v.isString() ? parseIsoDate (v.toString()) : std::nullopt;
        }
    }

    std::optional<Ymd> parseIsoDate (const juce::String& s)
    {
        if (s.length() != 10 || s[4] != '-' || s[7] != '-') return std::nullopt;
        const auto y = dmDigits (s, 0, 4), m = dmDigits (s, 5, 2), d = dmDigits (s, 8, 2);
        if (! y || ! m || ! d || *m < 1 || *m > 12 || *d < 1 || *d > dmDaysIn (*y, *m)) return std::nullopt;
        const Ymd v { *y, *m, *d };
        return dmInRange (v) ? std::optional<Ymd> (v) : std::nullopt;
    }

    juce::String formatIsoDate (Ymd v)
    {
        return juce::String (v.y).paddedLeft ('0', 4) + "-" + juce::String (v.m).paddedLeft ('0', 2) + "-" + juce::String (v.d).paddedLeft ('0', 2);
    }

    juce::String formatDisplay (Ymd v)
    {
        static const char* const names[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
        return juce::String (names[juce::jlimit (1, 12, v.m) - 1]) + " " + juce::String (v.d) + ", " + juce::String (v.y);
    }

    juce::String fieldText (const juce::var& value, bool range)
    {
        if (! range)
        {
            const auto one = dmFromVar (value);
            return one ? formatDisplay (*one) : juce::String ("Select a date");
        }

        const auto* obj = value.getDynamicObject();
        const auto from = obj != nullptr ? dmFromVar (obj->getProperty ("from")) : std::nullopt;
        if (! from) return "Select a range";

        const auto to = dmFromVar (obj->getProperty ("to"));
        if (! to || dmToDays (*to) == dmToDays (*from)) return formatDisplay (*from);
        return formatDisplay (*from) + " - " + formatDisplay (*to);
    }

    std::array<std::optional<Ymd>, 42> monthGrid (int year, int month)
    {
        month = juce::jlimit (1, 12, month);
        std::array<std::optional<Ymd>, 42> cells;
        const int first = dmToDays ({ year, month, 1 });
        const int lead = ((first + 4) % 7 + 7) % 7;   // 1970-01-01 was a Thursday; Sunday = 0
        const int count = dmDaysIn (year, month);
        for (int d = 1; d <= count && lead + d - 1 < 42; ++d)
            cells[size_t (lead + d - 1)] = Ymd { year, month, d };
        return cells;
    }

    Ymd moveDay (Ymd v, int days)
    {
        // 64-bit so an absurd step cannot overflow before the clamp.
        const auto target = juce::int64 (dmToDays (v)) + days;
        return dmFromDays (int (juce::jlimit<juce::int64> (dmMinDays, dmMaxDays, target)));
    }

    namespace { std::optional<Ymd> dmTodayOverride; }

    void overrideToday (std::optional<Ymd> day)  { dmTodayOverride = day; }

    Ymd todayYmd()
    {
        if (dmTodayOverride)
            return moveDay (*dmTodayOverride, 0);

        const auto now = juce::Time::getCurrentTime();
        return moveDay ({ now.getYear(), now.getMonth() + 1, now.getDayOfMonth() }, 0);
    }

    Ymd moveMonth (Ymd v, int months)
    {
        const auto index = juce::int64 (v.y) * 12 + (juce::jlimit (1, 12, v.m) - 1) + months;
        const auto clamped = juce::jlimit<juce::int64> (juce::int64 (dateYearMin) * 12, juce::int64 (dateYearMax) * 12 + 11, index);
        const int y = int (clamped / 12), m = int (clamped % 12) + 1;
        return { y, m, juce::jmin (v.d, dmDaysIn (y, m)) };
    }
}
