#include "Text.h"

#include <cmath>
#include <cstdlib>
#include <locale>
#include <sstream>

namespace openui::lang
{
    double parseDecimal (const juce::String& text)
    {
        auto p = text.getCharPointer();
        return juce::CharacterFunctions::readDoubleValue (p);   // strtod_l with the "C" locale
    }

    namespace
    {
        /** `%.*e` without the process locale. */
        std::string scientificDigits (double magnitude, int precision)
        {
            std::ostringstream out;
            out.imbue (std::locale::classic());
            out.precision (precision - 1);
            out << std::scientific << magnitude;
            return out.str();
        }
    }

    juce::String jsNumberToString (double value)
    {
        if (std::isnan (value))
            return "NaN";

        if (std::isinf (value))
            return value > 0 ? "Infinity" : "-Infinity";

        if (juce::exactlyEqual (value, 0.0))
            return "0";

        const juce::String sign (value < 0 ? "-" : "");
        const auto magnitude = std::abs (value);

        // Shortest digit string that reads back as the same double.
        std::string scientific;

        for (int precision = 1; precision <= 17; ++precision)
        {
            scientific = scientificDigits (magnitude, precision);

            if (juce::exactlyEqual (parseDecimal (scientific), magnitude))
                break;
        }

        const auto ePos = scientific.find ('e');
        std::string digits;

        for (auto c : scientific.substr (0, ePos))
            if (c != '.')
                digits += c;

        while (digits.size() > 1 && digits.back() == '0')
            digits.pop_back();

        // ECMA-262 Number::toString: k digits, decimal point after n of them.
        const auto k = (int) digits.size();
        const auto n = std::atoi (scientific.c_str() + ePos + 1) + 1;
        std::string out;

        if (k <= n && n <= 21)
            out = digits + std::string ((size_t) (n - k), '0');
        else if (0 < n && n <= 21)
            out = digits.substr (0, (size_t) n) + "." + digits.substr ((size_t) n);
        else if (-6 < n && n <= 0)
            out = "0." + std::string ((size_t) -n, '0') + digits;
        else
        {
            const auto e = n - 1;
            out = digits.substr (0, 1) + (k > 1 ? "." + digits.substr (1) : std::string())
                + "e" + (e >= 0 ? "+" : "-") + std::to_string (std::abs (e));
        }

        return sign + juce::String (out);
    }
}
