#include "ChartCore.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace openui::render::charts
{
    namespace
    {
        constexpr int corePaletteSize = 11;   // theme::Tokens::chart
        constexpr double coreLabelGap = 8.0, coreMinLabelWidth = 40.0, coreLabelPadding = 13.0, coreMinAxisHeight = 30.0;
        constexpr double coreAxisTopGap = 4.0;

        int coreFindOrAdd (ChartData& d, const juce::String& name)
        {
            const auto it = std::find (d.series.begin(), d.series.end(), name);

            if (it != d.series.end())
                return (int) (it - d.series.begin());

            d.series.push_back (name);
            d.values.emplace_back ((size_t) d.rows(), std::nullopt);
            return d.seriesCount() - 1;
        }

        juce::String coreLabelText (const juce::var& v)
        {
            return v.isVoid() || v.isUndefined() ? juce::String() : lang::toJsString (v);
        }

        /** The decimal digits of |x| as printf writes them with `fraction` digits after the point (no exponent). */
        std::string coreFixed (double ax, int fraction)
        {
            char buf[512];
            std::snprintf (buf, sizeof (buf), "%.*f", fraction, ax);
            return buf;
        }

        /** ECMA-262 Number::toString for x >= 0: the shortest digits that read back as x, written out in full from 1e-6
            to 1e21 and in exponent form outside ("1e+21", "1.5e+22"); "NaN" and "Infinity" for the non-finite. */
        std::string coreJsNumber (double ax)
        {
            if (std::isnan (ax))
                return "NaN";

            if (std::isinf (ax))
                return "Infinity";

            if (ax == 0.0)
                return "0";

            char buf[64] {};

            for (int count = 1; count <= 17; ++count)
            {
                std::snprintf (buf, sizeof (buf), "%.*e", count - 1, ax);

                if (! std::islessgreater (std::strtod (buf, nullptr), ax))
                    break;
            }

            const std::string text (buf);
            const auto e = text.find ('e');
            auto digits = text.substr (0, e);
            digits.erase (std::remove (digits.begin(), digits.end(), '.'), digits.end());
            const auto k = (int) digits.size();
            const auto n = std::atoi (text.c_str() + e + 1) + 1;   // where the decimal point goes (the spec's n)

            if (k <= n && n <= 21)
                return digits + std::string ((size_t) (n - k), '0');

            if (0 < n && n <= 21)
                return digits.substr (0, (size_t) n) + "." + digits.substr ((size_t) n);

            if (-6 < n && n <= 0)
                return "0." + std::string ((size_t) -n, '0') + digits;

            const auto mantissa = k == 1 ? digits : digits.substr (0, 1) + "." + digits.substr (1);
            return mantissa + (n - 1 < 0 ? "e-" : "e+") + std::to_string (std::abs (n - 1));
        }

        /** A non-negative decimal string rounded half up to `fraction` digits (JavaScript toFixed and halfExpand). */
        std::string coreRoundHalfUp (const std::string& decimal, int fraction)
        {
            const auto dot = decimal.find ('.');
            auto whole = decimal.substr (0, dot);
            auto part = dot == std::string::npos ? std::string() : decimal.substr (dot + 1);
            const bool up = (int) part.size() > fraction && part[(size_t) fraction] >= '5';
            part.resize ((size_t) fraction, '0');
            auto digits = whole + part;

            if (up)
            {
                int i = (int) digits.size() - 1;

                for (; i >= 0 && digits[(size_t) i] == '9'; --i)
                    digits[(size_t) i] = '0';

                if (i < 0)
                    digits.insert (digits.begin(), '1');
                else
                    ++digits[(size_t) i];
            }

            whole = digits.substr (0, digits.size() - (size_t) fraction);
            part = digits.substr (digits.size() - (size_t) fraction);
            return fraction == 0 ? whole : whole + "." + part;
        }

        /** JavaScript Number.prototype.toFixed: below 1e21 the exact value rounded, ties up; from 1e21, and for the
            non-finite, Number::toString. */
        juce::String coreToFixed (double x, int fraction)
        {
            if (std::isnan (x))
                return "NaN";

            const auto ax = std::abs (x);
            const auto text = ax >= 1e21 ? coreJsNumber (ax) : coreRoundHalfUp (coreFixed (ax, 60), fraction);
            return juce::String (x < 0.0 ? "-" : "") + juce::String (text);
        }

        /** The scaled value of `ax` with K/M/B/T: the unit index and the value divided down while it is 1000 or more. */
        std::pair<double, int> coreScaleDown (double ax)
        {
            int unit = 0;

            while (ax >= 1000.0 && unit < 4)
            {
                ax /= 1000.0;
                ++unit;
            }

            return { ax, unit };
        }
    }

    std::optional<double> toChartNumber (const juce::var& v)
    {
        if (v.isBool())
            return (bool) v ? 1.0 : 0.0;

        if (v.isInt() || v.isInt64() || v.isDouble())
        {
            const auto n = (double) v;
            return std::isfinite (n) ? std::optional<double> (n) : std::nullopt;
        }

        if (v.isString())
        {
            const auto s = v.toString();

            if (s.trim().isEmpty())
                return std::nullopt;

            const auto n = lang::stringToNumber (s);
            return std::isfinite (n) ? std::optional<double> (n) : std::nullopt;
        }

        return std::nullopt;
    }

    juce::Array<juce::var> asArray (const juce::var& v)
    {
        if (const auto* a = v.getArray())
            return *a;

        if (v.isVoid() || v.isUndefined())
            return {};

        return { v };
    }

    ChartData buildChartData (const juce::var& labels, const std::vector<SeriesInput>& series)
    {
        ChartData d;

        for (const auto& label : asArray (labels))
            d.categories.push_back (coreLabelText (label));

        for (const auto& s : series)
        {
            if (s.values.isEmpty() || d.empty())
                continue;   // a key is set only at rows below values.length: an empty series never appears

            auto& column = d.values[(size_t) coreFindOrAdd (d, s.category)];

            for (int i = 0; i < std::min (d.rows(), s.values.size()); ++i)
                column[(size_t) i] = toChartNumber (s.values[i]);
        }

        return d;
    }

    ChartData buildChartData (const juce::var& labels, const juce::var& series)
    {
        const auto rows = asArray (series);

        if (! rows.isEmpty() && rows[0].isArray())   // tabular: labels name the columns, column 0 the category
        {
            ChartData d;
            const auto names = asArray (labels);

            for (const auto& row : rows)
                d.categories.push_back (row.isArray() ? coreLabelText (row[0]) : juce::String());

            for (int c = 1; c < names.size(); ++c)
            {
                auto& column = d.values[(size_t) coreFindOrAdd (d, coreLabelText (names[c]))];

                for (int r = 0; r < rows.size(); ++r)
                {
                    const auto* cells = rows[r].getArray();
                    column[(size_t) r] = cells != nullptr && c < cells->size() ? toChartNumber ((*cells)[c]) : std::nullopt;
                }
            }

            return d;
        }

        std::vector<SeriesInput> inputs;

        for (const auto& item : rows)
        {
            if (lang::asComponent (item) == nullptr)
                continue;

            const auto category = item["category"];
            const auto* values = item["values"].getArray();

            if (category.isString() && values != nullptr)
                inputs.push_back ({ category.toString(), *values });
        }

        return buildChartData (labels, inputs);
    }

    int paletteIndexAt (int i, int n)
    {
        constexpr int mid = corePaletteSize / 2;

        if (n <= 0 || i < 0 || i >= n)
            return -1;

        if (n == 1)
            return mid;

        if (n == 2)
            return i == 0 ? std::max (mid - 1, 0) : std::min (mid + 1, corePaletteSize - 1);

        const auto offset = (n - 1) / 2;
        return ((mid + i - offset) % corePaletteSize + corePaletteSize) % corePaletteSize;
    }

    std::vector<int> paletteIndices (int n)
    {
        std::vector<int> out;

        for (int i = 0; i < n; ++i)
            out.push_back (paletteIndexAt (i, n));

        return out;
    }

    juce::String formatTick (double value)
    {
        const auto ax = std::abs (value);
        const std::pair<double, const char*> units[] = { { 1e12, "T" }, { 1e9, "B" }, { 1e6, "M" }, { 1e3, "K" } };

        for (const auto& [unit, suffix] : units)
            if (ax >= unit)
                return coreToFixed (value / unit, ax >= 10.0 * unit ? 0 : 1) + suffix;

        if (std::fmod (value, 1.0) != 0.0)
            return coreToFixed (value, 2);

        return juce::String ((juce::int64) value);
    }

    juce::String formatTooltipValue (double value)
    {
        const juce::String sign (value < 0.0 ? "-" : "");
        const auto ax = std::abs (value);

        if (ax < 100000.0)
        {
            // toLocaleString (en-US): at most three decimals, rounded half up from the shortest form, grouped by thousands.
            auto text = ax < 1e-6 ? std::string ("0") : coreRoundHalfUp (coreJsNumber (ax), 3);

            while (text.find ('.') != std::string::npos && (text.back() == '0' || text.back() == '.'))
                text.pop_back();

            auto whole = text.substr (0, text.find ('.'));
            const auto rest = text.substr (whole.size());

            for (int i = (int) whole.size() - 3; i > 0; i -= 3)
                whole.insert ((size_t) i, ",");

            return sign + juce::String (whole + rest);
        }

        static const char* const suffix[] = { "", "K", "M", "B", "T" };
        const auto [scaled, unit] = coreScaleDown (ax);   // NaN stays at no unit; Infinity scales to T, as in JavaScript
        return sign + juce::String (coreJsNumber (std::floor (scaled * 10.0) / 10.0)) + suffix[unit];
    }

    juce::String missingValueLabel()  { return "No data"; }

    juce::String tooltipValueText (std::optional<double> v)
    {
        return v ? formatTooltipValue (*v) : missingValueLabel();
    }

    int yAxisWidth (const std::vector<juce::String>& ticks, const juce::Font& font)
    {
        if (ticks.empty())
            return 40;

        float widest = 0.0f;

        for (const auto& t : ticks)
            widest = std::max (widest, juce::GlyphArrangement::getStringWidth (font, t));

        return std::max (20, std::min (200, (int) std::ceil (widest) + 10));
    }

    int tickCountFor (double height)
    {
        return std::max (2, (int) std::floor (height / 40.0));
    }

    XLabelPlan planXLabels (const std::vector<juce::String>& labels, double slot, const juce::Font& font, XLabelOptions o)
    {
        const auto singleLine = std::max (o.lineHeight + coreLabelPadding, coreMinAxisHeight);
        const auto cap = std::max (singleLine, std::floor (o.maxHeight));
        XLabelPlan plan { 0.0, 1, slot, singleLine };

        if (labels.empty() || slot <= 0.0)
            return plan;

        double widest = 0.0;

        for (const auto& l : labels)
            widest = std::max (widest, (double) juce::GlyphArrangement::getStringWidth (font, l));

        if (o.angled && widest > slot - coreLabelGap)
        {
            const auto sin45 = std::sin (juce::MathConstants<double>::pi / 4.0);
            plan.angle = -45.0;
            plan.interval = std::max (1, (int) std::ceil (o.lineHeight / sin45 / slot));
            plan.height = std::min (cap, std::max (singleLine, std::ceil ((widest + o.lineHeight) * sin45) + coreAxisTopGap));
            plan.labelWidth = std::max (0.0, (plan.height - coreAxisTopGap) / sin45 - o.lineHeight);
            return plan;
        }

        const auto minWidth = std::min (widest, coreMinLabelWidth) + coreLabelGap;
        plan.interval = std::min ((int) labels.size(), std::max (1, (int) std::ceil (minWidth / slot)));
        plan.labelWidth = slot * plan.interval - coreLabelGap;
        return plan;
    }

    juce::String truncateToWidth (const juce::String& text, double width, const juce::Font& font)
    {
        if (juce::GlyphArrangement::getStringWidth (font, text) <= width)
            return text;

        const auto ellipsis = juce::String::fromUTF8 ("\xe2\x80\xa6");
        int lo = 0, hi = text.length();   // the longest prefix that fits with the ellipsis: binary search

        while (lo < hi)
        {
            const auto mid = (lo + hi + 1) / 2;

            if (juce::GlyphArrangement::getStringWidth (font, text.substring (0, mid).trimEnd() + ellipsis) <= width)
                lo = mid;
            else
                hi = mid - 1;
        }

        if (lo == 0 && juce::GlyphArrangement::getStringWidth (font, ellipsis) > width)
            return {};

        return text.substring (0, lo).trimEnd() + ellipsis;
    }

    juce::Font chartLabelFont()
    {
        return juce::Font (juce::FontOptions().withName (juce::Font::getDefaultSansSerifFontName()).withPointHeight (12.0f));
    }
}
