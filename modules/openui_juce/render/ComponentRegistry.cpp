#include "ComponentRegistry.h"
#include "../components/embedded/Embedded.h"

#include <set>

namespace openui::render
{
    namespace
    {
        const juce::String registryRefPrefix = "#/$defs/";

        /** The vendored library, parsed once. Read it, never change it. */
        const juce::var& registryStandardLibrary()
        {
            static const juce::var library = juce::JSON::parse (
                juce::String::fromUTF8 (embedded::standardLibraryJson, embedded::standardLibraryJsonSize));
            return library;
        }

        /** Deep equality. Object keys are compared as a set unless `orderedKeys` (arrays are always
            ordered; numbers compare by value, so 1 equals 1.0). Children are never ordered. */
        bool registryJsonEqual (const juce::var& a, const juce::var& b, bool orderedKeys = false)
        {
            if (auto* oa = a.getDynamicObject())
            {
                auto* ob = b.getDynamicObject();

                if (ob == nullptr || oa->getProperties().size() != ob->getProperties().size())
                    return false;

                for (int i = 0; i < oa->getProperties().size(); ++i)
                {
                    const auto name = oa->getProperties().getName (i);

                    if ((orderedKeys && name != ob->getProperties().getName (i))
                        || ! ob->hasProperty (name)
                        || ! registryJsonEqual (oa->getProperties().getValueAt (i), ob->getProperty (name)))
                        return false;
                }

                return true;
            }

            if (auto* aa = a.getArray())
            {
                auto* ab = b.getArray();

                if (ab == nullptr || aa->size() != ab->size())
                    return false;

                for (int i = 0; i < aa->size(); ++i)
                    if (! registryJsonEqual ((*aa)[i], (*ab)[i]))
                        return false;

                return true;
            }

            if (b.getDynamicObject() != nullptr || b.getArray() != nullptr)
                return false;

            if (a.isString() || b.isString())
                return a.isString() && b.isString() && a.toString() == b.toString();

            if (a.isBool() || b.isBool())
                return a.isBool() && b.isBool() && (bool) a == (bool) b;

            if ((a.isInt() || a.isInt64() || a.isDouble()) && (b.isInt() || b.isInt64() || b.isDouble()))
                return juce::exactlyEqual ((double) a, (double) b);

            return a.isVoid() == b.isVoid();   // both void (JSON null)
        }

        /** Two component schemas are the same when they are JSON-equal and their top-level
            `properties` list the props in the same order: those keys are the argument positions.
            Every other key order is irrelevant (a backend may re-serialise with sorted keys). */
        bool registrySchemaEqual (const juce::var& a, const juce::var& b)
        {
            auto* oa = a.getDynamicObject();
            auto* ob = b.getDynamicObject();

            if (oa == nullptr || ob == nullptr)
                return registryJsonEqual (a, b);

            if (oa->getProperties().size() != ob->getProperties().size())
                return false;

            for (const auto& entry : oa->getProperties())
            {
                if (! ob->hasProperty (entry.name)
                    || ! registryJsonEqual (entry.value, ob->getProperty (entry.name), entry.name.toString() == "properties"))
                    return false;
            }

            return true;
        }

        bool registryEmptySchema (const juce::var& schema)
        {
            auto* object = schema.getDynamicObject();
            return object == nullptr || object->getProperties().size() == 0;
        }

        /** True when `type` has ` | ` outside every bracket: `(A | B)[]` needs the parentheses, `(A | B)[]` inside does not. */
        bool registryHasTopLevelUnion (const juce::String& type)
        {
            int depth = 0;

            for (int i = 0; i < type.length(); ++i)
            {
                const auto c = type[i];

                if (c == '(' || c == '{' || c == '[' || c == '<')            ++depth;
                else if (c == ')' || c == '}' || c == ']' || c == '>')       --depth;
                else if (depth == 0 && type.substring (i, i + 3) == " | ")   return true;
            }

            return false;
        }

        juce::String registryTypeName (const juce::var& schema);

        juce::String registryObjectType (const juce::var& schema)
        {
            if (auto* properties = schema["properties"].getDynamicObject())
            {
                const auto required = schema["required"];
                juce::StringArray parts;

                for (const auto& p : properties->getProperties())
                {
                    const bool optional = ! (required.isArray() && required.getArray()->contains (p.name.toString()))
                                          || p.value.hasProperty ("default");
                    parts.add (p.name.toString() + (optional ? "?: " : ": ") + registryTypeName (p.value));
                }

                return "{" + parts.joinIntoString (", ") + "}";
            }

            if (schema["additionalProperties"].isObject())
                return "Record<string, " + registryTypeName (schema["additionalProperties"]) + ">";

            return "Record<string, any>";
        }

        /** The TypeScript-like type of a schema, as the reference prints it in a signature. */
        juce::String registryTypeName (const juce::var& schema)
        {
            if (registryEmptySchema (schema))
                return "any";

            const auto ref = schema["$ref"].toString();

            if (ref.startsWith (registryRefPrefix))
                return ref.fromFirstOccurrenceOf (registryRefPrefix, false, false);

            const auto joined = [] (const juce::var& list, const std::function<juce::String (const juce::var&)>& one)
            {
                juce::StringArray out;

                if (auto* array = list.getArray())
                    for (const auto& item : *array)
                        out.add (one (item));

                return out.joinIntoString (" | ");
            };

            if (schema["anyOf"].isArray())  return joined (schema["anyOf"], [] (const juce::var& s) { return registryTypeName (s); });
            if (schema["enum"].isArray())   return joined (schema["enum"], [] (const juce::var& v) { return juce::JSON::toString (v, true); });
            if (schema.hasProperty ("const"))  return juce::JSON::toString (schema["const"], true);

            const auto type = schema["type"];

            if (type.isArray())
            {
                juce::StringArray names;

                for (const auto& t : *type.getArray())
                    if (t.toString() != "null")
                        names.add (t.toString());

                return names.isEmpty() ? juce::String ("null") : names.joinIntoString (" | ");
            }

            const auto name = type.toString();

            if (name == "array")
            {
                const auto item = registryTypeName (schema["items"]);
                return (registryHasTopLevelUnion (item) ? "(" + item + ")" : item) + "[]";
            }

            if (name == "object")
                return registryObjectType (schema);

            if (name == "integer")
                return "number";   // spec/prompt.md 5.1: the primitives are string, number, boolean and any (the reference prints number)

            if (name == "string" || name == "number" || name == "boolean" || name == "null")
                return name;

            return "any";
        }

        bool registrySignatureBinds (const juce::String& signature, const juce::String& prop)
        {
            for (const auto* head : { "(", " " })
                for (const auto* mark : { ": $binding<", "?: $binding<" })
                    if (signature.contains (juce::String (head) + prop + mark))
                        return true;

            return false;
        }

        juce::StringArray registryBindable (const ComponentDef& def)
        {
            auto bindable = def.bindable;
            const auto& standard = registryStandardLibrary();

            if (registrySchemaEqual (standard["schema"]["$defs"][juce::Identifier (def.name)], def.propsSchema))
            {
                const auto signature = standard["components"][juce::Identifier (def.name)]["signature"].toString();

                if (auto* properties = def.propsSchema["properties"].getDynamicObject())
                    for (const auto& p : properties->getProperties())
                        if (registrySignatureBinds (signature, p.name.toString()))
                            bindable.addIfNotAlreadyThere (p.name.toString());
            }

            return bindable;
        }

        juce::String registrySignature (const ComponentDef& def)
        {
            const auto bindable = registryBindable (def);
            const auto required = def.propsSchema["required"];
            juce::StringArray parts;

            if (auto* properties = def.propsSchema["properties"].getDynamicObject())
            {
                for (const auto& p : properties->getProperties())
                {
                    const auto name = p.name.toString();
                    const bool optional = ! (required.isArray() && required.getArray()->contains (name)) || p.value.hasProperty ("default");
                    auto type = registryTypeName (p.value);

                    if (bindable.contains (name))
                        type = "$binding<" + type + ">";

                    parts.add (name + (optional ? "?: " : ": ") + type);
                }
            }

            return def.name + "(" + parts.joinIntoString (", ") + ")";
        }

        /** Adds every `$defs` name `schema` refers to. */
        void registryCollectRefs (const juce::var& schema, std::set<juce::String>& into)
        {
            if (auto* object = schema.getDynamicObject())
            {
                for (const auto& p : object->getProperties())
                {
                    if (p.name.toString() == "$ref" && p.value.toString().startsWith (registryRefPrefix))
                        into.insert (p.value.toString().fromFirstOccurrenceOf (registryRefPrefix, false, false));
                    else
                        registryCollectRefs (p.value, into);
                }
            }
            else if (auto* array = schema.getArray())
            {
                for (const auto& item : *array)
                    registryCollectRefs (item, into);
            }
        }
        /** The vendored library's componentGroups, notes included, keeping only the registered names (spec/prompt.md 3.1:
            a grouped component must exist). A group left with none is dropped. Anything else is ungrouped, so the prompt
            lists it under "Other". */
        juce::var registryGroupsFor (const juce::Array<juce::var>& registered)
        {
            juce::Array<juce::var> out;

            if (const auto* groups = registryStandardLibrary()["componentGroups"].getArray())
            {
                for (const auto& group : *groups)
                {
                    juce::Array<juce::var> kept;

                    if (const auto* members = group["components"].getArray())
                        for (const auto& name : *members)
                            if (registered.contains (name))
                                kept.add (name);

                    if (kept.isEmpty())
                        continue;

                    auto* entry = new juce::DynamicObject();
                    entry->setProperty ("name", group["name"]);
                    entry->setProperty ("components", kept);

                    if (group.hasProperty ("notes"))
                        entry->setProperty ("notes", group["notes"].clone());

                    out.add (juce::var (entry));
                }
            }

            return out;
        }
    }

    void ComponentRegistry::add (ComponentDef def)
    {
        if (def.propsSchema.isVoid())
            return;   // no schema, nothing to validate against: ignore it and keep any earlier definition

        for (auto& existing : defs)
        {
            if (existing.name == def.name)
            {
                existing = std::move (def);
                return;
            }
        }

        defs.push_back (std::move (def));
    }

    juce::var ComponentRegistry::standardSchema (const juce::String& name)
    {
        return registryStandardLibrary()["schema"]["$defs"][juce::Identifier (name)].clone();
    }

    juce::String ComponentRegistry::standardDescription (const juce::String& name)
    {
        return registryStandardLibrary()["components"][juce::Identifier (name)]["description"].toString();
    }

    const ComponentDef* ComponentRegistry::find (const juce::String& name, const juce::var& librarySpec) const
    {
        for (const auto& def : defs)
            if (def.name == name)
                return registrySchemaEqual (librarySpec["schema"]["$defs"][juce::Identifier (name)], def.propsSchema) ? &def : nullptr;

        return nullptr;
    }

    juce::StringArray ComponentRegistry::unregisteredIn (const juce::var& librarySpec)
    {
        juce::StringArray names;
        const auto& schema = librarySpec["schema"];
        const auto standardNames = registryStandardLibrary()["schema"]["properties"];

        if (auto* definitions = schema["$defs"].getDynamicObject())
            for (const auto& entry : definitions->getProperties())
                if (! schema["properties"].hasProperty (entry.name) && standardNames.hasProperty (entry.name))
                    names.add (entry.name.toString());

        return names;
    }

    juce::var ComponentRegistry::librarySpec (const juce::String& root) const
    {
        auto* components = new juce::DynamicObject();
        auto* properties = new juce::DynamicObject();
        auto* definitions = new juce::DynamicObject();
        juce::Array<juce::var> names;
        std::set<juce::String> refs;

        for (const auto& def : defs)
        {
            auto* entry = new juce::DynamicObject();
            entry->setProperty ("signature", registrySignature (def));
            entry->setProperty ("description", def.description);
            components->setProperty (def.name, juce::var (entry));

            auto* ref = new juce::DynamicObject();
            ref->setProperty ("$ref", registryRefPrefix + def.name);
            properties->setProperty (def.name, juce::var (ref));
            names.add (def.name);

            definitions->setProperty (def.name, def.propsSchema.clone());
            registryCollectRefs (def.propsSchema, refs);
        }

        // Carry over what the schemas refer to but nobody registered, from the vendored file;
        // ActionExpression always (a custom action prop refers to it by convention).
        refs.insert ("ActionExpression");
        const auto standardDefs = registryStandardLibrary()["schema"]["$defs"];
        std::set<juce::String> done;

        while (! refs.empty())
        {
            const auto name = *refs.begin();
            refs.erase (refs.begin());

            if (! done.insert (name).second || definitions->hasProperty (name) || ! standardDefs.hasProperty (name))
                continue;

            definitions->setProperty (name, standardDefs[juce::Identifier (name)].clone());
            registryCollectRefs (standardDefs[juce::Identifier (name)], refs);
        }

        auto* schema = new juce::DynamicObject();
        schema->setProperty ("$schema", "https://json-schema.org/draft/2020-12/schema");
        schema->setProperty ("type", "object");
        schema->setProperty ("properties", juce::var (properties));
        schema->setProperty ("required", juce::var (names));
        schema->setProperty ("additionalProperties", false);
        schema->setProperty ("$defs", juce::var (definitions));

        auto* spec = new juce::DynamicObject();
        spec->setProperty ("root", root);
        spec->setProperty ("components", juce::var (components));
        spec->setProperty ("componentGroups", registryGroupsFor (names));
        spec->setProperty ("schema", juce::var (schema));
        return juce::var (spec);
    }
}
