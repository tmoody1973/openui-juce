#include "Canonical.h"
#include "Values.h"

namespace openui::lang
{
    juce::var summarize (const juce::var& value)
    {
        if (const auto* component = asComponent (value))
        {
            auto* props = new juce::DynamicObject();

            for (const auto& p : component->getProperties())
                if (auto s = summarize (p.value); ! isNull (s))
                    props->setProperty (p.name, s);   // a null or absent prop is left out

            auto* summary = new juce::DynamicObject();
            summary->setProperty ("type", component->type);
            summary->setProperty ("props", props);
            return summary;
        }

        if (const auto* binding = asBinding (value))
        {
            auto* summary = new juce::DynamicObject();
            summary->setProperty ("$binding", binding->target);
            return summary;
        }

        if (const auto* action = asAction (value))
        {
            juce::Array<juce::var> steps;

            for (const auto& step : action->steps)
            {
                if (step.inert)
                    continue;   // spec 6.3: it does nothing (the reference's empty plan)

                auto* entry = new juce::DynamicObject();
                entry->setProperty ("action", step.action);
                entry->setProperty ("args", summarize (juce::var (step.args)));
                steps.add (entry);
            }

            auto* summary = new juce::DynamicObject();
            summary->setProperty ("actions", steps);
            return summary;
        }

        if (const auto* items = value.getArray())
        {
            juce::Array<juce::var> out;

            for (const auto& item : *items)
                out.add (summarize (item));   // array elements are kept as they are, null included

            return out;
        }

        if (const auto* object = value.getDynamicObject())
        {
            auto* out = new juce::DynamicObject();

            for (const auto& p : object->getProperties())
                out->setProperty (p.name, summarize (p.value));

            return out;
        }

        return value;
    }

    juce::var toCanonical (const Evaluated& e)
    {
        juce::Array<juce::var> errors, errorObjects;

        // errors as { code, statementId }; errorObjects as the structural fields of spec 8.3.
        // An empty field is left out.
        const auto put = [] (juce::DynamicObject& o, const char* key, const juce::String& v)
        {
            if (v.isNotEmpty())
                o.setProperty (key, v);
        };

        for (const auto& d : e.errors)
        {
            auto* entry = new juce::DynamicObject();
            put (*entry, "code", d.code);
            put (*entry, "statementId", d.statementId);
            errors.add (entry);

            auto* object = new juce::DynamicObject();
            put (*object, "source", d.source);
            put (*object, "code", d.code);
            put (*object, "statementId", d.statementId);
            put (*object, "component", d.component);
            put (*object, "path", d.path);
            errorObjects.add (object);
        }

        auto* out = new juce::DynamicObject();
        out->setProperty ("root", isNull (e.root) ? juce::var() : summarize (e.root));
        out->setProperty ("errors", errors);
        out->setProperty ("errorObjects", errorObjects);
        out->setProperty ("unresolved", e.unresolved);
        out->setProperty ("orphans", e.orphans);
        out->setProperty ("incomplete", e.incomplete);
        out->setProperty ("state", e.state.isObject() ? summarize (e.state) : juce::var (new juce::DynamicObject()));
        return out;
    }
}
