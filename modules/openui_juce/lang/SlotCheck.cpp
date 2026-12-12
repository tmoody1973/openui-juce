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
            return asComponent (value) != nullptr;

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
