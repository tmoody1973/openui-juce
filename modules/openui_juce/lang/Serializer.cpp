#include "Serializer.h"
#include "Text.h"
#include "Values.h"

#include <cmath>
#include <set>

namespace openui::lang
{
    namespace
    {
        bool isName (const juce::String& key)
        {
            const auto text = toU32 (key);

            if (text.empty() || ! isIdentStart (text[0]) || isKeyword (key))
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

                if (const auto* a = asAction (value))
                    return actions (*a);

                if (isNull (value))     return "null";
                if (value.isBool())     return (bool) value ? "true" : "false";
                if (isNumber (value))
                {
                    const auto n = (double) value;
                    // Infinity is not a literal in the language: 1e999 lexes back to it. NaN reads back as null.
                    return std::isnan (n) ? "null" : std::isinf (n) ? (n > 0 ? "1e999" : "-1e999") : jsNumberToString (n);
                }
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
            /** Spec 6.3: one step is its call alone; any other count is `Action([...])`. Inert steps
                are left out, so an inert action stays one after a reload (`Action([])`). */
            juce::String actions (const ActionValue& a) const
            {
                juce::StringArray calls;

                for (const auto& step : a.steps)
                    if (! step.inert)
                        calls.add (stepCall (step));

                return calls.size() == 1 ? calls[0] : "Action([" + calls.joinIntoString (", ") + "])";
            }

            /** `@Set`, `@Reset` and `@Run` write their targets as names; the rest write their args.
                ponytail: a Set writes its value as evaluated at stream end, not its expression. */
            juce::String stepCall (const ActionStep& step) const
            {
                juce::StringArray args;

                for (int i = 0; i < step.args.size(); ++i)
                {
                    const auto& arg = step.args.getReference (i);
                    const bool isTarget = step.action == "Reset" || ((step.action == "Set" || step.action == "Run") && i == 0);
                    args.add (isTarget && arg.isString() ? arg.toString() : write (arg));
                }

                return "@" + step.action + "(" + args.joinIntoString (", ") + ")";
            }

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
