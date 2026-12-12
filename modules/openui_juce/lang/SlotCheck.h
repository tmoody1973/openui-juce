#pragma once

#include "Schema.h"

namespace openui::lang
{
    /** Does a prop's or list item's value fit its slot (spec 8.4)? A component-only slot takes any
        component. Enum checks wait for the stream to end; type checks run while streaming (spec 8.2).
        A non-empty plain list of actions fits where an action fits (spec 6.3). */
    bool fitsSlot (const juce::var& value, const juce::var& schema, const SchemaContext& ctx, bool componentOnly, bool streamEnded);

    /** The kind check alone, for a written value whose contents read runtime (design 6.2): a list slot
        needs an array, a component-only slot a component, an action slot an action. */
    bool fitsSlotKind (const juce::var& value, const juce::var& schema, const SchemaContext& ctx, bool componentOnly);
}
