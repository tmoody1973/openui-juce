#include "SlotCheck.h"

#include <algorithm>

namespace openui::lang
{
    namespace
    {
        /** Spec 6.3: a plain list of actions is data the component receives as it is, not an error. */
        bool isActionList (const juce::var& value, const juce::var& schema, const SchemaContext& ctx)
        {
            const auto* items = value.getArray();
            return items != nullptr && ! items->isEmpty()
                && std::all_of (items->begin(), items->end(), [&] (const juce::var& item)
                                { return asAction (item) != nullptr && fitsSchema (item, schema, ctx); });
        }
    }

    bool fitsSlot (const juce::var& value, const juce::var& schema, const SchemaContext& ctx, bool componentOnly, bool streamEnded)
    {
        if (componentOnly)
        {
            // A list of lists (Carousel's slides): every element of every inner list is a component (spec 8.4 looks through `items`).
            if (const auto* list = value.getArray(); list != nullptr && isListSchema (schema))
            {
                const auto inner = schema.getProperty ("items", juce::var());
                return inner.isObject() && std::all_of (list->begin(), list->end(), [&] (const juce::var& v)
                                                        { return v.isVoid() || fitsSlot (v, inner, ctx, true, streamEnded); });
            }

            return asComponent (value) != nullptr;
        }

        if (fitsSchema (value, schema, ctx) || isActionList (value, schema, ctx))
            return true;

        if (streamEnded || ! schema.hasProperty ("enum"))
            return false;

        // ponytail: only the slot's own enum waits; an enum nested under anyOf or items is checked at once
        juce::DynamicObject::Ptr withoutEnum (new juce::DynamicObject());

        for (const auto& p : schema.getDynamicObject()->getProperties())
            if (p.name.toString() != "enum")
                withoutEnum->setProperty (p.name, p.value);

        return fitsSchema (value, juce::var (withoutEnum.get()), ctx);
    }

    bool fitsSlotKind (const juce::var& value, const juce::var& schema, const SchemaContext& ctx, bool componentOnly)
    {
        if (isListSchema (schema))
            return value.isArray();

        if (componentOnly)
            return asComponent (value) != nullptr;

        if (isActionSlot (schema, ctx))
            return asAction (value) != nullptr || isActionList (value, schema, ctx);

        return true;
    }
}
