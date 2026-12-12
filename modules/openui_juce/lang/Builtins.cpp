#include "Builtins.h"
#include "Collate.h"
#include "Values.h"

#include <algorithm>
#include <cmath>
#include <vector>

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

        /** JavaScript Math.round: a half rounds toward +infinity. floor (x + 0.5) gets
            0.49999999999999994 wrong; std::round sends negative halves away from zero. */
        double jsRound (double x)
        {
            auto r = std::round (x);

            if (juce::exactlyEqual (x - r, 0.5))
                r += 1;

            return r;
        }

        /** Spec 3.4 @Sort: numbers, or non-empty strings that parse as numbers, compare as numbers
            (the reference implementation's `aIsNumeric`); else string forms, null as "". */
        int compareForSort (const juce::var& a, const juce::var& b)
        {
            const auto numeric = [] (const juce::var& v)
            {
                return isNumber (v) || (v.isString() && v.toString().isNotEmpty() && ! std::isnan (stringToNumber (v.toString())));
            };

            if (numeric (a) && numeric (b))
            {
                const auto x = toNumber (a), y = toNumber (b);
                return x < y ? -1 : (y < x ? 1 : 0);
            }

            return localeCompare (isNull (a) ? juce::String() : toJsString (a), isNull (b) ? juce::String() : toJsString (b));
        }

        /** Stable merge sort of `items[begin, end)` through `scratch`.
            ponytail: hand-rolled because the spec's comparator is not a strict weak order for mixed
            numbers and strings, and std::stable_sort requires one. */
        template <typename Cmp>
        void mergeSort (std::vector<juce::var>& items, std::vector<juce::var>& scratch, size_t begin, size_t end, Cmp& cmp)
        {
            if (end - begin < 2)
                return;

            const auto mid = begin + (end - begin) / 2;
            mergeSort (items, scratch, begin, mid, cmp);
            mergeSort (items, scratch, mid, end, cmp);

            auto left = begin, right = mid;

            for (auto out = begin; out < end; ++out)
                scratch[out] = (right >= end || (left < mid && cmp (items[right], items[left]) >= 0)) ? items[left++] : items[right++];

            std::copy (scratch.begin() + (long) begin, scratch.begin() + (long) end, items.begin() + (long) begin);
        }

        juce::var sortBy (const juce::Array<juce::var>& source, const juce::String& path, bool descending)
        {
            std::vector<juce::var> items (source.begin(), source.end()), scratch (items.size());
            auto cmp = [&] (const juce::var& a, const juce::var& b)
            {
                const auto c = compareForSort (field (a, path), field (b, path));
                return descending ? -c : c;
            };

            mergeSort (items, scratch, 0, items.size(), cmp);

            juce::Array<juce::var> sorted;

            for (auto& item : items)
                sorted.add (std::move (item));

            return sorted;
        }
    }

    const juce::StringArray& builtinFunctionNames()
    {
        static const juce::StringArray names { "Count", "First", "Last", "Sum", "Avg", "Min", "Max", "Filter",
                                               "Sort", "Round", "Abs", "Floor", "Ceil", "Each" };
        return names;
    }

    bool isBuiltinFunction (const juce::String& name)
    {
        return builtinFunctionNames().contains (name);
    }

    const juce::StringArray& builtinActionNames()
    {
        static const juce::StringArray names { "Set", "Reset", "Run", "ToAssistant", "OpenUrl" };
        return names;
    }

    bool isBuiltinAction (const juce::String& name)
    {
        return builtinActionNames().contains (name);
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

        if (name == "Sort")
        {
            if (items == nullptr)
                return args[0];   // a non-array is returned unchanged

            const bool descending = args[2].isString() && args[2].toString() == "desc";
            return sortBy (*items, isNull (args[1]) ? juce::String() : toJsString (args[1]), descending);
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
