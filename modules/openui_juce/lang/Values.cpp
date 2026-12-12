#include "Values.h"
#include "Text.h"

#include <cmath>
#include <limits>

namespace openui::lang
{
    const ComponentValue* asComponent (const juce::var& v)  { return dynamic_cast<const ComponentValue*> (v.getDynamicObject()); }
    const BindingValue* asBinding (const juce::var& v)      { return dynamic_cast<const BindingValue*> (v.getDynamicObject()); }
    const ActionValue* asAction (const juce::var& v)        { return dynamic_cast<const ActionValue*> (v.getDynamicObject()); }

    juce::var mutationResult (const juce::String& status, const juce::var& data, const juce::var& error)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("status", status);
        o->setProperty ("data", data);
        o->setProperty ("error", error);
        return o;
    }

    bool isNumber (const juce::var& v)  { return v.isInt() || v.isInt64() || v.isDouble(); }
    bool isNull (const juce::var& v)    { return v.isVoid() || v.isUndefined(); }

    namespace
    {
        constexpr auto nan = std::numeric_limits<double>::quiet_NaN();

        bool isJsWhitespace (juce::juce_wchar c)
        {
            return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0B || c == 0x0C || c == 0xA0
                || c == 0xFEFF || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029
                || c == 0x202F || c == 0x205F || c == 0x3000;
        }

        /** Unsigned integer in `radix` from s[at..]; NaN when empty or a digit is out of range. */
        double radixInteger (const U32& s, size_t at, int radix)
        {
            if (at >= s.size())
                return nan;

            double value = 0;

            for (auto i = at; i < s.size(); ++i)
            {
                const auto c = s[i];
                const int digit = isDigit (c) ? (int) (c - '0')
                                : (c >= 'a' && c <= 'z') ? (int) (c - 'a' + 10)
                                : (c >= 'A' && c <= 'Z') ? (int) (c - 'A' + 10) : 99;

                if (digit >= radix)
                    return nan;

                value = value * radix + digit;
            }

            return value;
        }

        /** StrDecimalLiteral: [+-] (digits [. digits] | . digits) [e [+-] digits], or Infinity. */
        bool isDecimalLiteral (const U32& s)
        {
            size_t i = 0;

            if (i < s.size() && (s[i] == '+' || s[i] == '-'))
                ++i;

            if (s.compare (i, U32::npos, U"Infinity") == 0)
                return true;

            size_t digits = 0;

            while (i < s.size() && isDigit (s[i])) { ++i; ++digits; }

            if (i < s.size() && s[i] == '.')
            {
                ++i;

                while (i < s.size() && isDigit (s[i])) { ++i; ++digits; }
            }

            if (digits == 0)
                return false;

            if (i < s.size() && (s[i] == 'e' || s[i] == 'E'))
            {
                ++i;

                if (i < s.size() && (s[i] == '+' || s[i] == '-'))
                    ++i;

                size_t expDigits = 0;

                while (i < s.size() && isDigit (s[i])) { ++i; ++expDigits; }

                if (expDigits == 0)
                    return false;
            }

            return i == s.size();
        }

        /** ToPrimitive for arrays and objects (the hint-less case), as a string. */
        juce::String objectToString (const juce::var& v)
        {
            if (const auto* array = v.getArray())
            {
                juce::StringArray parts;

                for (const auto& item : *array)
                    parts.add (isNull (item) ? juce::String() : toJsString (item));

                return parts.joinIntoString (",");
            }

            return "[object Object]";
        }

        bool isObjectLike (const juce::var& v)  { return v.isArray() || v.isObject(); }
    }

    double stringToNumber (const juce::String& text)
    {
        auto s = toU32 (text);

        while (! s.empty() && isJsWhitespace ((juce::juce_wchar) s.front())) s.erase (s.begin());
        while (! s.empty() && isJsWhitespace ((juce::juce_wchar) s.back()))  s.pop_back();

        if (s.empty())
            return 0;

        if (s.size() > 2 && s[0] == '0')
        {
            const auto p = s[1];

            if (p == 'x' || p == 'X') return radixInteger (s, 2, 16);
            if (p == 'o' || p == 'O') return radixInteger (s, 2, 8);
            if (p == 'b' || p == 'B') return radixInteger (s, 2, 2);
        }

        if (! isDecimalLiteral (s))
            return nan;

        const auto ascii = fromU32 (s);

        if (ascii.endsWith ("Infinity"))
            return ascii.startsWith ("-") ? -std::numeric_limits<double>::infinity() : std::numeric_limits<double>::infinity();

        return parseDecimal (ascii);
    }

    double toNumber (const juce::var& v)
    {
        double result = 0;

        if (isNumber (v))       result = (double) v;
        else if (v.isBool())    result = (bool) v ? 1 : 0;
        else if (v.isString())  result = stringToNumber (v.toString());

        return std::isnan (result) ? 0 : result;
    }

    bool isTruthy (const juce::var& v)
    {
        if (isNull (v))     return false;
        if (v.isBool())     return (bool) v;
        if (isNumber (v))   { const auto d = (double) v; return ! std::isnan (d) && ! juce::exactlyEqual (d, 0.0); }
        if (v.isString())   return v.toString().isNotEmpty();
        return true;
    }

    juce::String toJsString (const juce::var& v)
    {
        if (isNull (v))         return {};
        if (v.isBool())         return (bool) v ? "true" : "false";
        if (isNumber (v))       return jsNumberToString ((double) v);
        if (v.isString())       return v.toString();
        return objectToString (v);
    }

    bool looselyEquals (const juce::var& a, const juce::var& b)
    {
        if (isNull (a) || isNull (b))
            return isNull (a) && isNull (b);

        if (isNumber (a) && isNumber (b))   return juce::exactlyEqual ((double) a, (double) b);
        if (a.isString() && b.isString())   return a.toString() == b.toString();
        if (a.isBool() && b.isBool())       return (bool) a == (bool) b;

        if (isObjectLike (a) && isObjectLike (b))
            return a.getDynamicObject() != nullptr && a.getDynamicObject() == b.getDynamicObject();

        if (isNumber (a) && b.isString())   return juce::exactlyEqual ((double) a, stringToNumber (b.toString()));
        if (a.isString() && isNumber (b))   return looselyEquals (b, a);
        if (a.isBool())                     return looselyEquals ((bool) a ? 1.0 : 0.0, b);
        if (b.isBool())                     return looselyEquals (a, (bool) b ? 1.0 : 0.0);
        if (isObjectLike (a))               return looselyEquals (objectToString (a), b);
        if (isObjectLike (b))               return looselyEquals (a, objectToString (b));
        return false;
    }
}
