#include "Builtins.h"
#include "Values.h"

#include <cmath>

namespace openui::lang
{
    namespace
    {
        const juce::Array<juce::var>* arrayOf (const juce::var& v)  { return v.getArray(); }

        /** `a.b.c` field path into an element; empty path is the element itself. */
        juce::var field (const juce::var& element, const juce::String& path)
        {
            if (path.isEmpty())
                return element;

            auto current = element;

            for (const auto& part : juce::StringArray::fromTokens (path, ".", ""))
            {
                if (part.isEmpty() || ! current.isObject() || asComponent (current) != nullptr)
                    return {};

                current = current.getDynamicObject()->getProperty (part);
            }

            return current;
        }

        bool matches (const juce::var& value, const juce::String& op, const juce::var& target)
        {
            if (op == "==")        return looselyEquals (value, target);
            if (op == "!=")        return ! looselyEquals (value, target);
            if (op == ">")         return toNumber (value) > toNumber (target);
            if (op == "<")         return toNumber (value) < toNumber (target);
            if (op == ">=")        return toNumber (value) >= toNumber (target);
            if (op == "<=")        return toNumber (value) <= toNumber (target);
            if (op == "contains")  return toJsString (value).contains (toJsString (target));
            return false;   // an unknown op matches nothing
        }

        /** Applies `fn` through nested lists (spec 3.4: @Round, @Abs, @Floor, @Ceil). */
        template <typename Fn>
        juce::var mapNumbers (const juce::var& v, Fn&& fn)
        {
            if (const auto* items = arrayOf (v))
            {
                juce::Array<juce::var> out;

                for (const auto& item : *items)
                    out.add (mapNumbers (item, fn));

                return out;
            }

            return fn (toNumber (v));
        }

        double jsRound (double x)  { return std::floor (x + 0.5); }   // Math.round: a half rounds up
    }

    bool isBuiltinFunction (const juce::String& name)
    {
        static const juce::StringArray names { "Count", "First", "Last", "Sum", "Avg", "Min", "Max", "Filter",
                                               "Sort", "Round", "Abs", "Floor", "Ceil", "Each" };
        return names.contains (name);
    }

    bool isBuiltinAction (const juce::String& name)
    {
        static const juce::StringArray names { "Set", "Reset", "Run", "ToAssistant", "OpenUrl" };
        return names.contains (name);
    }

    juce::var callBuiltin (const juce::String& name, const juce::Array<juce::var>& args)
    {
        const auto* items = arrayOf (args[0]);
        const auto count = items != nullptr ? items->size() : 0;

        if (name == "Count")  return (double) count;
        if (name == "First")  return count > 0 ? items->getFirst() : juce::var();
        if (name == "Last")   return count > 0 ? items->getLast() : juce::var();

        if (name == "Sum" || name == "Avg" || name == "Min" || name == "Max")
        {
            if (count == 0)
                return 0.0;

            double sum = 0, low = toNumber (items->getFirst()), high = low;

            for (const auto& item : *items)
            {
                const auto n = toNumber (item);
                sum += n;
                low = std::min (low, n);
                high = std::max (high, n);
            }

            return name == "Sum" ? sum : name == "Avg" ? sum / count : name == "Min" ? low : high;
        }

        if (name == "Filter")
        {
            juce::Array<juce::var> kept;
            const auto path = args[1].toString();
            const auto op = isNull (args[2]) ? juce::String ("==") : args[2].toString();

            for (int i = 0; i < count; ++i)
                if (matches (field ((*items)[i], path), op, args[3]))
                    kept.add ((*items)[i]);

            return kept;
        }

        if (name == "Round")
        {
            const auto scale = std::pow (10.0, toNumber (args[1]));
            return mapNumbers (args[0], [scale] (double x) { return jsRound (x * scale) / scale; });
        }

        if (name == "Abs")    return mapNumbers (args[0], [] (double x) { return std::abs (x); });
        if (name == "Floor")  return mapNumbers (args[0], [] (double x) { return std::floor (x); });
        if (name == "Ceil")   return mapNumbers (args[0], [] (double x) { return std::ceil (x); });

        return {};
    }
}
