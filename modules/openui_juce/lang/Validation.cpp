#include "Validation.h"
#include "Text.h"
#include <cmath>
#include <regex>

namespace openui::lang
{
    namespace
    {
        bool validationIsNumber (const juce::var& v)  { return v.isInt() || v.isInt64() || v.isDouble(); }

        bool validationIsEmpty (const juce::var& v)
        {
            if (v.isVoid() || v.isUndefined())  return true;
            if (v.isString())                   return v.toString().isEmpty();
            if (auto* array = v.getArray())     return array->isEmpty();
            if (auto* object = v.getDynamicObject())  return object->getProperties().size() == 0;
            return false;
        }

        /** True when the pattern matches somewhere in `text`. An invalid or too complex
            pattern returns `fallback` instead of throwing. */
        bool validationSearch (const juce::String& pattern, const juce::String& text, bool fallback)
        {
            try
            {
                return std::regex_search (text.toStdString(), std::regex (pattern.toStdString(), std::regex::ECMAScript));
            }
            catch (const std::exception&)
            {
                return fallback;
            }
        }

        /** Length in characters of the longest ECMAScript StrDecimalLiteral prefix of `s` (after
            leading whitespace), or 0 when there is none. Mirrors parseFloat. */
        size_t validationNumberPrefix (const juce::String& s, double& value)
        {
            const auto text = s.toStdString();
            size_t i = 0;
            const auto digits = [&] { const auto from = i; while (i < text.size() && text[i] >= '0' && text[i] <= '9') ++i; return i - from; };

            if (i < text.size() && (text[i] == '+' || text[i] == '-'))
                ++i;

            if (text.compare (i, 8, "Infinity") == 0)
            {
                value = text[0] == '-' ? -INFINITY : INFINITY;
                return i + 8;
            }

            const auto whole = digits();
            size_t fraction = 0;

            if (i < text.size() && text[i] == '.')
            {
                const auto dot = i++;
                fraction = digits();

                if (whole == 0 && fraction == 0)
                    i = dot;
            }

            if (whole == 0 && fraction == 0)
                return 0;

            if (i < text.size() && (text[i] == 'e' || text[i] == 'E'))
            {
                const auto mark = i++;

                if (i < text.size() && (text[i] == '+' || text[i] == '-'))
                    ++i;

                if (digits() == 0)
                    i = mark;
            }

            value = parseDecimal (juce::String (text.substr (0, i)));
            return i;
        }

        bool validationIsNumeric (const juce::var& v)
        {
            if (validationIsNumber (v))
                return ! std::isnan ((double) v);

            if (! v.isString())
                return false;

            const auto trimmed = v.toString().trim();
            double ignored = 0;
            return trimmed.isNotEmpty() && validationNumberPrefix (trimmed, ignored) > 0;
        }

        /** The numeric value for min and max: a number, or a string's ECMAScript parseFloat (Task 6
            ruling): leading whitespace skipped, the longest numeric prefix ("12abc" is 12). No prefix
            is NaN, which no comparison fails, so the rule passes. */
        std::optional<double> validationNumberOf (const juce::var& v)
        {
            if (validationIsNumber (v))
                return (double) v;

            if (! v.isString())
                return std::nullopt;

            double result = 0;

            if (validationNumberPrefix (v.toString().trim(), result) > 0)
                return result;

            return std::nullopt;
        }

        /** A string's length in UTF-16 code units, as JavaScript counts it; an array's size. */
        std::optional<double> validationLengthOf (const juce::var& v)
        {
            if (v.isString())
                return (double) (juce::CharPointer_UTF16::getBytesRequiredFor (v.toString().getCharPointer()) / 2);

            if (auto* array = v.getArray())
                return (double) array->size();

            return std::nullopt;
        }

        bool validationRuleFails (const juce::String& rule, const juce::var& arg, const juce::var& value)
        {
            if (rule == "required")  return (bool) arg && validationIsEmpty (value);

            if (validationIsEmpty (value))
                return false;

            if (rule == "email")    return (bool) arg && value.isString() && ! validationSearch (R"(^[^\s@]+@[^\s@]+\.[^\s@]+$)", value.toString(), true);
            if (rule == "url")      return (bool) arg && value.isString() && ! validationSearch (R"(^[A-Za-z][A-Za-z0-9+.\-]*://[^\s/?#]+[^\s]*$)", value.toString(), true);
            if (rule == "numeric")  return (bool) arg && ! validationIsNumeric (value);

            if (rule == "pattern")
                return arg.isString() && value.isString() && ! validationSearch (arg.toString(), value.toString(), true);

            if (! validationIsNumber (arg))
                return false;

            if (rule == "minLength" || rule == "maxLength")
            {
                const auto length = validationLengthOf (value);
                return length.has_value() && (rule == "minLength" ? *length < (double) arg : *length > (double) arg);
            }

            if (rule == "min" || rule == "max")
            {
                const auto number = validationNumberOf (value);
                return number.has_value() && (rule == "min" ? *number < (double) arg : *number > (double) arg);
            }

            return false;
        }
    }

    std::optional<juce::String> firstFailingRule (const juce::var& value, const juce::var& rules)
    {
        auto* object = rules.getDynamicObject();

        if (object == nullptr)
            return std::nullopt;

        try
        {
            for (const auto& entry : object->getProperties())
                if (validationRuleFails (entry.name.toString(), entry.value, value))
                    return entry.name.toString();
        }
        catch (const std::exception&)
        {
            // A rule that cannot be evaluated counts as passing, like an invalid pattern.
        }

        return std::nullopt;
    }
}
