#include "Schema.h"

#include <algorithm>
#include <cmath>

namespace openui::lang
{
    namespace
    {
        const juce::String refPrefix = "#/$defs/";

        // prompt.md 2.3: action names are `actions` plus ActionExpression, OpenUrl and ToAssistant.
        const juce::StringArray builtinActionRefs { "ActionExpression", "OpenUrl", "ToAssistant" };

        bool isActionName (const juce::String& name, const SchemaContext& ctx)
        {
            return builtinActionRefs.contains (name) || ctx.actions.contains (name);
        }

        /** The def name a schema points at with `$ref: "#/$defs/Name"`, or empty. */
        juce::String refName (const juce::var& schema)
        {
            const auto ref = schema.getProperty ("$ref", juce::var()).toString();
            return ref.startsWith (refPrefix) ? ref.fromFirstOccurrenceOf (refPrefix, false, false) : juce::String();
        }

        bool matchesType (const juce::var& value, const juce::String& type)
        {
            if (type == "string")   return value.isString();
            if (type == "boolean")  return value.isBool();
            if (type == "array")    return value.isArray();
            if (type == "object")   return value.isObject();
            if (type == "null")     return isNull (value);
            if (type == "number")   return isNumber (value);

            if (type == "integer")
            {
                if (! isNumber (value))
                    return false;

                const double d = value;
                return juce::exactlyEqual (d, std::floor (d));
            }

            return true;   // an unknown type name constrains nothing
        }

        bool fitsTypes (const juce::var& value, const juce::var& types)
        {
            if (types.isString())
                return matchesType (value, types.toString());

            if (const auto* list = types.getArray())
                for (const auto& t : *list)
                    if (matchesType (value, t.toString()))
                        return true;

            return ! types.isArray();   // a non-string, non-array `type` is ignored
        }

        bool fitsAt (const juce::var& value, const juce::var& schema, const SchemaContext& ctx, juce::StringArray& refsAtThisValue);

        bool fitsRef (const juce::var& value, const juce::String& name, const SchemaContext& ctx, juce::StringArray& refs)
        {
            if (ctx.components.contains (name))   // a component slot takes components and nothing else
            {
                const auto* component = asComponent (value);
                return component != nullptr && component->type == name;
            }

            // Spec 6.3: in 1.0 an action position accepts any action or Action([...]).
            if (isActionName (name, ctx) && asAction (value) != nullptr)
                return true;

            if (refs.contains (name))
                return true;   // a cycle that consumes no value constrains nothing

            const auto target = ctx.defs.getProperty (name, juce::var());
            if (! target.isObject())
                return false;

            refs.add (name);
            const bool ok = fitsAt (value, target, ctx, refs);
            refs.remove (refs.size() - 1);
            return ok;
        }

        bool fitsChildren (const juce::var& value, const juce::var& schema, const SchemaContext& ctx)
        {
            if (const auto* list = value.getArray())
            {
                const auto items = schema.getProperty ("items", juce::var());
                if (items.isObject())
                    for (const auto& item : *list)
                    {
                        juce::StringArray fresh;
                        if (! fitsAt (item, items, ctx, fresh))
                            return false;
                    }
            }

            if (const auto* object = value.getDynamicObject())
            {
                const auto properties = schema.getProperty ("properties", juce::var());

                // Spec 8.2 missing-required, null-required, type-mismatch: a property whose schema has a default
                // is repaired by fillSchemaDefaults when absent, null or misfit, so it never stops the object fitting.
                const auto hasDefault = [&properties] (const juce::String& name)
                    { return properties.getProperty (name, juce::var()).hasProperty ("default"); };

                if (const auto* required = schema.getProperty ("required", juce::var()).getArray())
                    for (const auto& name : *required)
                        if (! object->hasProperty (juce::Identifier (name.toString())) && ! hasDefault (name.toString()))
                            return false;

                if (const auto* propSchemas = properties.getDynamicObject())
                    for (const auto& entry : propSchemas->getProperties())
                        if (object->hasProperty (entry.name))
                        {
                            juce::StringArray fresh;
                            if (! fitsAt (object->getProperty (entry.name), entry.value, ctx, fresh) && ! hasDefault (entry.name.toString()))
                                return false;
                        }
            }

            return true;
        }

        bool fitsAt (const juce::var& value, const juce::var& schema, const SchemaContext& ctx, juce::StringArray& refs)
        {
            if (! schema.isObject())
                return true;

            if (const auto name = refName (schema); name.isNotEmpty())
                return fitsRef (value, name, ctx, refs);

            if (const auto* branches = schema.getProperty ("anyOf", juce::var()).getArray())
            {
                bool any = false;
                for (const auto& branch : *branches)
                {
                    auto copy = refs;
                    if (fitsAt (value, branch, ctx, copy)) { any = true; break; }
                }
                if (! any)
                    return false;
            }

            if (schema.hasProperty ("type") && ! fitsTypes (value, schema["type"]))
                return false;

            if (schema.hasProperty ("const") && ! (value == schema["const"]))
                return false;

            if (const auto* options = schema.getProperty ("enum", juce::var()).getArray())
            {
                bool found = false;
                for (const auto& option : *options)
                    if (value == option) { found = true; break; }
                if (! found)
                    return false;
            }

            return fitsChildren (value, schema, ctx);
        }

        /** `value` with schema defaults applied at every depth (spec 8.2): a property with a default that is
            absent (when required), null (when required) or misfit takes the default. Built as a new value
            only where something changed (`changed` is set); an untouched subtree is returned as the same
            object. The argument is never written to. Components, actions and bindings, and anything
            outside the walked schema, come back as they are. */
        juce::var fillAt (const juce::var& value, const juce::var& schema, const SchemaContext& ctx, juce::StringArray& refs, bool& changed)
        {
            if (! schema.isObject() || asComponent (value) != nullptr || asAction (value) != nullptr || asBinding (value) != nullptr)
                return value;

            if (const auto name = refName (schema); name.isNotEmpty())
            {
                const auto target = ctx.defs.getProperty (name, juce::var());

                if (ctx.components.contains (name) || isActionName (name, ctx) || refs.contains (name) || ! target.isObject())
                    return value;

                refs.add (name);
                auto filled = fillAt (value, target, ctx, refs, changed);
                refs.remove (refs.size() - 1);
                return filled;
            }

            if (const auto* branches = schema.getProperty ("anyOf", juce::var()).getArray())
                for (const auto& branch : *branches)
                {
                    auto copy = refs;

                    if (fitsAt (value, branch, ctx, copy))
                    {
                        copy = refs;
                        return fillAt (value, branch, ctx, copy, changed);
                    }
                }

            if (const auto* list = value.getArray())
            {
                const auto items = schema.getProperty ("items", juce::var());

                if (! items.isObject())
                    return value;

                juce::Array<juce::var> filled;
                bool any = false;

                for (const auto& item : *list)
                {
                    juce::StringArray fresh;
                    filled.add (fillAt (item, items, ctx, fresh, any));
                }

                if (! any)
                    return value;

                changed = true;
                return filled;
            }

            if (const auto* object = value.getDynamicObject())
            {
                const auto properties = schema.getProperty ("properties", juce::var());
                const auto* propSchemas = properties.getDynamicObject();

                if (propSchemas == nullptr)
                    return value;

                const auto* required = schema.getProperty ("required", juce::var()).getArray();
                const auto isRequired = [required] (const juce::Identifier& id)
                    { return required != nullptr && required->contains (id.toString()); };

                juce::NamedValueSet result;
                bool any = false;

                for (const auto& entry : object->getProperties())
                {
                    const auto propSchema = propSchemas->getProperty (entry.name);
                    juce::StringArray fresh;
                    const bool repair = propSchema.hasProperty ("default")
                                     && ((isNull (entry.value) && isRequired (entry.name)) || ! fitsAt (entry.value, propSchema, ctx, fresh));

                    if (repair)
                    {
                        result.set (entry.name, propSchema["default"]);
                        any = true;
                    }
                    else
                    {
                        fresh.clear();
                        result.set (entry.name, fillAt (entry.value, propSchema, ctx, fresh, any));
                    }
                }

                if (required != nullptr)
                    for (const auto& name : *required)
                    {
                        const juce::Identifier id (name.toString());

                        if (! object->hasProperty (id) && propSchemas->getProperty (id).hasProperty ("default"))
                        {
                            result.set (id, propSchemas->getProperty (id)["default"]);
                            any = true;
                        }
                    }

                if (! any)
                    return value;

                changed = true;
                juce::DynamicObject::Ptr filled (new juce::DynamicObject());

                for (const auto& entry : result)
                    filled->setProperty (entry.name, entry.value);

                return juce::var (filled.get());
            }

            return value;
        }

        bool isComponentRef (const juce::var& schema, const SchemaContext& ctx)
        {
            const auto name = refName (schema);
            return name.isNotEmpty() && ctx.components.contains (name);
        }
    }

    SchemaContext SchemaContext::fromSchema (const juce::var& librarySchema)
    {
        SchemaContext ctx { librarySchema.getProperty ("$defs", juce::var()), {}, {} };

        if (const auto* props = librarySchema.getProperty ("properties", juce::var()).getDynamicObject())
            for (const auto& entry : props->getProperties())
                ctx.components.add (entry.name.toString());

        // A standard component that nobody registered is still a component to a slot that lists it (spec 8.4).
        if (const auto* extra = librarySchema.getProperty ("x-unregistered-components", juce::var()).getArray())
            for (const auto& name : *extra)
                ctx.components.addIfNotAlreadyThere (name.toString());

        if (const auto* actions = librarySchema.getProperty ("actions", juce::var()).getDynamicObject())
            for (const auto& entry : actions->getProperties())
                ctx.actions.add (entry.name.toString());

        return ctx;
    }

    bool fitsSchema (const juce::var& value, const juce::var& schema, const SchemaContext& ctx)
    {
        juce::StringArray refs;
        return fitsAt (value, schema, ctx, refs);
    }

    juce::var fillSchemaDefaults (const juce::var& value, const juce::var& schema, const SchemaContext& ctx)
    {
        juce::StringArray refs;
        bool changed = false;
        return fillAt (value, schema, ctx, refs, changed);
    }

    bool isComponentOnlySlot (const juce::var& schema, const SchemaContext& ctx)
    {
        if (const auto* branches = schema.getProperty ("anyOf", juce::var()).getArray())
        {
            if (branches->isEmpty())
                return false;

            for (const auto& branch : *branches)
                if (! isComponentOnlySlot (branch, ctx))
                    return false;

            return true;
        }

        if (isComponentRef (schema, ctx))
            return true;

        const auto items = schema.getProperty ("items", juce::var());
        return items.isObject() && isComponentOnlySlot (items, ctx);
    }

    bool isActionSlot (const juce::var& schema, const SchemaContext& ctx)
    {
        if (const auto* branches = schema.getProperty ("anyOf", juce::var()).getArray())
            return ! branches->isEmpty()
                && std::all_of (branches->begin(), branches->end(), [&ctx] (const juce::var& b) { return isActionSlot (b, ctx); });

        const auto name = refName (schema);
        return name.isNotEmpty() && isActionName (name, ctx);
    }

    bool isListSchema (const juce::var& schema)
    {
        if (const auto* branches = schema.getProperty ("anyOf", juce::var()).getArray())
        {
            if (branches->isEmpty())
                return false;

            for (const auto& branch : *branches)
                if (! isListSchema (branch))
                    return false;

            return true;
        }

        return schema.getProperty ("type", juce::var()).toString() == "array";
    }
}
