#include "Library.h"

namespace openui::lang
{
    namespace
    {
        /** Props named `name: $binding<` or `name?: $binding<` in a signature. */
        juce::StringArray bindableProps (const juce::String& signature)
        {
            juce::StringArray names;
            auto rest = signature;

            for (auto at = rest.indexOf ("$binding<"); at >= 0; at = rest.indexOf ("$binding<"))
            {
                auto head = rest.substring (0, at).trimEnd();

                if (head.endsWithChar (':'))
                {
                    head = head.dropLastCharacters (1).trimEnd();

                    if (head.endsWithChar ('?'))
                        head = head.dropLastCharacters (1);

                    names.add (head.fromLastOccurrenceOf (" ", false, false).fromLastOccurrenceOf ("(", false, false));
                }

                rest = rest.substring (at + 9);
            }

            return names;
        }

        /** Params from a schema entry: `properties` in key order, `required`. */
        CallSpec readCall (const juce::String& name, const juce::var& schema, const juce::StringArray& bindable = {})
        {
            CallSpec spec { name, {}, {} };
            const auto required = schema["required"];

            if (auto* props = schema["properties"].getDynamicObject())
            {
                for (const auto& p : props->getProperties())
                {
                    const auto key = p.name.toString();
                    spec.props.push_back ({ key,
                                            required.isArray() && required.getArray()->contains (key),
                                            bindable.contains (key),
                                            p.value });
                }
            }

            return spec;
        }
    }

    std::optional<Library> Library::fromJson (const juce::var& spec, const juce::StringArray& extraComponents)
    {
        const auto schema = spec["schema"];

        if (! spec.isObject() || ! schema.isObject())
            return std::nullopt;

        Library lib;
        lib.root = spec["root"].isString() ? spec["root"].toString() : juce::String();
        lib.schemaContext = SchemaContext::fromSchema (schema, extraComponents);

        if (auto* names = schema["properties"].getDynamicObject())
        {
            for (const auto& c : names->getProperties())
            {
                const auto name = c.name.toString();
                const auto signature = spec["components"][c.name]["signature"].toString();
                lib.components[name] = readCall (name, schema["$defs"][c.name], bindableProps (signature));
            }
        }

        auto readParams = [] (const juce::var& group, std::map<juce::String, CallSpec>& into)
        {
            if (auto* entries = group.getDynamicObject())
                for (const auto& e : entries->getProperties())
                {
                    into[e.name.toString()] = readCall (e.name.toString(), e.value["params"]);
                    into[e.name.toString()].returns = e.value["returns"];
                }
        };

        readParams (schema["functions"], lib.functions);
        readParams (schema["actions"], lib.actions);

        if (lib.root.isNotEmpty() && lib.findComponent (lib.root) == nullptr)
            return std::nullopt;   // prompt.md 2.2: root must name a component

        return lib;
    }

juce::StringArray Library::functionNames() const
{
    juce::StringArray names;

    for (const auto& entry : functions)
        names.add (entry.first);

    for (const auto& entry : actions)
        names.add (entry.first);

    return names;
}

juce::StringArray Library::componentNames() const
{
    juce::StringArray names;

    for (const auto& entry : components)
        names.add (entry.first);

    return names;
}

    const CallSpec* Library::findComponent (const juce::String& name) const
    {
        const auto it = components.find (name);
        return it != components.end() ? &it->second : nullptr;
    }

    const CallSpec* Library::findFunction (const juce::String& name) const
    {
        const auto it = functions.find (name);
        return it != functions.end() ? &it->second : nullptr;
    }

    const CallSpec* Library::findAction (const juce::String& name) const
    {
        const auto it = actions.find (name);
        return it != actions.end() ? &it->second : nullptr;
    }
}
