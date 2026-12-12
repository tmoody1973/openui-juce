#include "Serializer.h"
#include "Text.h"
#include "Values.h"

#include <set>

namespace openui::lang
{
    namespace
    {
        bool isName (const juce::String& key)
        {
            const auto text = toU32 (key);

            if (text.empty() || ! isIdentStart (text[0]))
                return false;

            for (auto c : text)
                if (! isIdentChar (c))
                    return false;

            return true;
        }

        juce::String quote (const juce::String& s)
        {
            return juce::JSON::toString (juce::var (s), juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none));
        }

        class Writer
        {
        public:
            explicit Writer (const Library& l) : lib (l) {}

            /** Named components below `value`, children before parents. */
            void collect (const juce::var& value)
            {
                if (const auto* c = asComponent (value))
                {
                    for (const auto& p : c->getProperties())
                        collect (p.value);

                    if (c->name.isNotEmpty() && seen.insert (c->name).second)
                        order.push_back (c);
                }
                else if (const auto* items = value.getArray())
                {
                    for (const auto& item : *items)
                        collect (item);
                }
                else if (const auto* object = value.getDynamicObject(); object != nullptr && asBinding (value) == nullptr)
                {
                    for (const auto& p : object->getProperties())
                        collect (p.value);
                }
            }

            juce::String write (const juce::var& value) const
            {
                if (const auto* c = asComponent (value))
                    return c->name.isNotEmpty() ? c->name : call (*c);

                if (const auto* b = asBinding (value))
                    return b->target;

                if (isNull (value))     return "null";
                if (value.isBool())     return (bool) value ? "true" : "false";
                if (isNumber (value))   return jsNumberToString ((double) value);
                if (value.isString())   return quote (value.toString());

                juce::StringArray parts;

                if (const auto* items = value.getArray())
                {
                    for (const auto& item : *items)
                        parts.add (write (item));

                    return "[" + parts.joinIntoString (", ") + "]";
                }

                for (const auto& p : value.getDynamicObject()->getProperties())
                {
                    const auto key = p.name.toString();
                    parts.add ((isName (key) ? key : quote (key)) + ": " + write (p.value));
                }

                return "{" + parts.joinIntoString (", ") + "}";
            }

            std::vector<const ComponentValue*> order;

            /** Positional args in schema order; null fills a gap, trailing optional nulls go. */
            juce::String call (const ComponentValue& c) const
            {
                juce::StringArray args;
                const auto* spec = lib.findComponent (c.type);

                if (spec != nullptr)
                {
                    for (const auto& prop : spec->props)
                        args.add (c.hasProperty (prop.name) ? write (c.getProperty (prop.name)) : juce::String ("null"));

                    for (auto i = (int) spec->props.size() - 1; i >= 0 && args[i] == "null" && ! spec->props[(size_t) i].required; --i)
                        args.remove (i);
                }

                return c.type + "(" + args.joinIntoString (", ") + ")";
            }

        private:
            const Library& lib;
            std::set<juce::String> seen;
        };
    }

    juce::String serializeProgram (const Evaluated& e, const Library& lib)
    {
        const auto* root = asComponent (e.root);

        if (root == nullptr)
            return {};

        Writer writer (lib);
        writer.collect (e.root);

        juce::StringArray lines;
        // Spec 9.2: the entry statement comes first, under its own name (`root = page` writes root).
        lines.add ((e.entry.isNotEmpty() ? e.entry : juce::String ("root")) + " = " + writer.call (*root));

        for (const auto* c : writer.order)
            if (c != root)
                lines.add (c->name + " = " + writer.call (*c));

        if (const auto* state = e.state.getDynamicObject())
            for (const auto& p : state->getProperties())
                lines.add (p.name.toString() + " = " + writer.write (p.value));

        return lines.joinIntoString ("\n");
    }
}
