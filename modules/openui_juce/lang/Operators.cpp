#include "Operators.h"
#include "Values.h"

#include <cmath>

namespace openui::lang
{
    namespace
    {
        /** One element's field: an object's property, or an array's element at a digit key. */
        juce::var readField (const juce::var& target, const juce::String& field)
        {
            if (const auto* items = target.getArray())
            {
                const bool isIndex = field.isNotEmpty() && field.containsOnly ("0123456789")
                                  && (field == "0" || ! field.startsWithChar ('0'));
                return isIndex && field.getLargeIntValue() < items->size() ? (*items)[field.getIntValue()] : juce::var();
            }

            // No object holds an empty key (evalObject writes it as "?"), and a JUCE property
            // name cannot be empty: a half-typed o["k"] streams as o[""] and reads null.
            if (field.isNotEmpty() && target.isObject() && asComponent (target) == nullptr && asBinding (target) == nullptr)
                return target.getDynamicObject()->getProperty (field);

            return {};
        }
    }

    juce::var readMember (const juce::var& target, const juce::String& field)
    {
        if (const auto* items = target.getArray())
        {
            if (field == "length")
                return (double) items->size();

            juce::Array<juce::var> plucked;

            for (const auto& item : *items)
                plucked.add (readField (item, field));

            return plucked;
        }

        return readField (target, field);
    }

    juce::var readIndex (const juce::var& target, const juce::var& key)
    {
        if (const auto* items = target.getArray())
        {
            if (! isNumber (key))
                return {};

            const auto i = (double) key;
            return juce::exactlyEqual (i, std::floor (i)) && i >= 0 && i < items->size() ? (*items)[(int) i] : juce::var();
        }

        if (isNull (key))
            return {};

        return readMember (target.isArray() ? juce::var() : target, toJsString (key));
    }

    juce::var applyBinary (const juce::String& op, const juce::var& left, const juce::var& right)
    {
        if (op == "+")
        {
            if (left.isString() || right.isString())
                return toJsString (left) + toJsString (right);

            return toNumber (left) + toNumber (right);
        }

        if (op == "==")  return looselyEquals (left, right);
        if (op == "!=")  return ! looselyEquals (left, right);

        const auto a = toNumber (left), b = toNumber (right);

        if (op == "-")   return a - b;
        if (op == "*")   return a * b;
        if (op == "/")   return juce::exactlyEqual (b, 0.0) ? 0.0 : a / b;   // spec 3.2: divisor 0 gives 0
        if (op == "%")   return juce::exactlyEqual (b, 0.0) ? 0.0 : std::fmod (a, b);
        if (op == ">")   return a > b;
        if (op == "<")   return a < b;
        if (op == ">=")  return a >= b;
        if (op == "<=")  return a <= b;
        return {};
    }
}
