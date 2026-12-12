#include "Compare.h"

#include <functional>
#include <vector>

namespace openui::fixtures
{
    namespace
    {
        juce::String toJson (const juce::var& v)
        {
            return juce::JSON::toString (v, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none));
        }

        bool isNumber (const juce::var& v)  { return v.isInt() || v.isInt64() || v.isDouble(); }

        bool mismatch (juce::String& why, const juce::String& path, const juce::var& expected, const juce::var& actual)
        {
            why = (path.isEmpty() ? "/" : path) + ": expected " + toJson (expected) + ", got " + toJson (actual);
            return false;
        }

        /** Deep equality; numbers by value; on failure `why` names the first differing path. */
        bool equal (const juce::var& actual, const juce::var& expected, const juce::String& path, juce::String& why)
        {
            if (isNumber (expected))
                return (isNumber (actual) && juce::exactlyEqual ((double) actual, (double) expected)) || mismatch (why, path, expected, actual);

            if (expected.isBool())
                return (actual.isBool() && (bool) actual == (bool) expected) || mismatch (why, path, expected, actual);

            if (expected.isString())
                return (actual.isString() && actual.toString() == expected.toString()) || mismatch (why, path, expected, actual);

            if (expected.isArray())
            {
                if (! actual.isArray() || actual.size() != expected.size())
                    return mismatch (why, path, expected, actual);

                for (int i = 0; i < expected.size(); ++i)
                    if (! equal (actual[i], expected[i], path + "/" + juce::String (i), why))
                        return false;

                return true;
            }

            if (auto* expectedObject = expected.getDynamicObject())
            {
                auto* actualObject = actual.getDynamicObject();

                if (actualObject == nullptr)
                    return mismatch (why, path, expected, actual);

                for (const auto& prop : actualObject->getProperties())
                    if (! expectedObject->hasProperty (prop.name))
                        return mismatch (why, path + "/" + prop.name.toString(), juce::var ("<absent>"), prop.value);

                for (const auto& prop : expectedObject->getProperties())
                {
                    const auto childPath = path + "/" + prop.name.toString();

                    if (! actualObject->hasProperty (prop.name))
                        return mismatch (why, childPath, prop.value, juce::var ("<missing>"));

                    if (! equal (actualObject->getProperty (prop.name), prop.value, childPath, why))
                        return false;
                }

                return true;
            }

            // JSON null parses to a void var.
            return actual.isVoid() || mismatch (why, path, expected, actual);
        }

        /** Multiset match: a perfect pairing of expected and actual entries (Kuhn's algorithm),
            so a loosely specified expected entry cannot take the only partner of a strict one. */
        bool compareMultiset (const juce::var& actual, const juce::var& expected, const juce::String& path, juce::String& why)
        {
            if (! actual.isArray() || ! expected.isArray() || actual.size() != expected.size())
                return mismatch (why, path, expected, actual);

            const int n = expected.size();
            std::vector<int> partnerOfActual ((size_t) n, -1);

            std::function<bool (int, std::vector<bool>&)> assign = [&] (int e, std::vector<bool>& seen)
            {
                for (int a = 0; a < n; ++a)
                {
                    if (seen[(size_t) a] || ! matchesListedKeys (actual[a], expected[e]))
                        continue;

                    seen[(size_t) a] = true;

                    if (partnerOfActual[(size_t) a] < 0 || assign (partnerOfActual[(size_t) a], seen))
                    {
                        partnerOfActual[(size_t) a] = e;
                        return true;
                    }
                }

                return false;
            };

            for (int e = 0; e < n; ++e)
            {
                std::vector<bool> seen ((size_t) n, false);

                if (! assign (e, seen))
                    return mismatch (why, path + "/" + juce::String (e), expected[e], actual);
            }

            return true;
        }

        juce::StringArray asSortedSet (const juce::var& v)
        {
            juce::StringArray items;

            if (auto* array = v.getArray())
                for (const auto& item : *array)
                    items.add (item.toString());

            items.removeDuplicates (false);
            items.sort (false);
            return items;
        }

        bool compareSet (const juce::var& actual, const juce::var& expected, const juce::String& path, juce::String& why)
        {
            if (! actual.isArray() || asSortedSet (actual) != asSortedSet (expected))
                return mismatch (why, path, expected, actual);

            return true;
        }
    }

    /** True when every key the expected entry lists equals `actual`'s; a key `actual` lacks reads
        as null (README: only the listed keys are compared; the reference runner reads `a[k] ?? null`). */
    bool matchesListedKeys (const juce::var& actual, const juce::var& expected)
    {
        auto* expectedObject = expected.getDynamicObject();
        auto* actualObject = actual.getDynamicObject();

        if (expectedObject == nullptr || actualObject == nullptr)
        {
            juce::String ignored;
            return equal (actual, expected, {}, ignored);
        }

        for (const auto& prop : expectedObject->getProperties())
        {
            juce::String ignored;

            if (! equal (actualObject->getProperty (prop.name), prop.value, {}, ignored))
                return false;
        }

        return true;
    }

    CompareResult compareCanonical (const juce::var& actual, const juce::var& expected)
    {
        auto* expectedObject = expected.getDynamicObject();

        if (expectedObject == nullptr)
            return { false, "expected.json is not an object" };

        if (actual.getDynamicObject() == nullptr)
            return { false, "adapter output is not an object: " + toJson (actual) };

        for (const auto& prop : expectedObject->getProperties())
        {
            const auto key = prop.name.toString();
            const auto path = "/" + key;
            juce::String why;

            if (! actual.hasProperty (prop.name))
                return { false, path + ": missing from adapter output" };

            const auto& actualValue = actual[prop.name];
            bool ok = false;

            if (key == "errors" || key == "errorObjects")
                ok = compareMultiset (actualValue, prop.value, path, why);
            else if (key == "unresolved" || key == "orphans")
                ok = compareSet (actualValue, prop.value, path, why);
            else
                ok = equal (actualValue, prop.value, path, why);

            if (! ok)
                return { false, why };
        }

        return { true, {} };
    }

    CompareResult compareJson (const juce::var& actual, const juce::var& expected)
    {
        juce::String why;
        const bool same = equal (actual, expected, {}, why);
        return { same, why };
    }
}
