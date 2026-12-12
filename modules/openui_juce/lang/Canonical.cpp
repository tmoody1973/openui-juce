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
        juce::Array<juce::var> errors;

        for (const auto& d : e.errors)
        {
            auto* entry = new juce::DynamicObject();
            entry->setProperty ("code", d.code);

            if (d.statementId.isNotEmpty())
                entry->setProperty ("statementId", d.statementId);

            errors.add (entry);
        }

        auto* out = new juce::DynamicObject();
        out->setProperty ("root", isNull (e.root) ? juce::var() : summarize (e.root));
        out->setProperty ("errors", errors);
        out->setProperty ("unresolved", e.unresolved);
        out->setProperty ("orphans", e.orphans);
        out->setProperty ("incomplete", e.incomplete);
        out->setProperty ("state", e.state.isObject() ? summarize (e.state) : juce::var (new juce::DynamicObject()));
        return out;
    }
}
