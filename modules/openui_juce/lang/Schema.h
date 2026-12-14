#pragma once

#include <juce_core/juce_core.h>

namespace openui::lang
{
    /** The `$defs` of a library schema plus the names that are components (the keys of its top-level
        `properties`) and actions (the keys of `actions`). A `$ref` to a component name fits only a
        ComponentValue of that type; a `$ref` to an action name (these, ActionExpression, OpenUrl, ToAssistant) fits any ActionValue. */
    struct SchemaContext
    {
        juce::var defs;
        juce::StringArray components, actions;

        /** `extraComponents`: standard components a slot may list that the schema's `properties` leaves out
            (the host did not register them). Passed in, never read from the exported schema (R12). */
        static SchemaContext fromSchema (const juce::var& librarySchema, const juce::StringArray& extraComponents = {});
    };

    /** Does `value` fit `schema`? A JSON Schema subset: type, enum, const, anyOf, $ref (#/$defs/Name),
        items, properties, required. Unknown keywords fit. `ctx` carries the `$defs` and component names. */
    bool fitsSchema (const juce::var& value, const juce::var& schema, const SchemaContext& ctx);

    /** Spec 8.2 at every depth: a property whose schema has a default takes it when absent (required props),
        null (required props) or misfit. Returns the argument itself when nothing needed filling, else a new
        value that shares the untouched subtrees; the argument is never written to. Components, actions and
        bindings are left alone. fitsSchema accepts exactly what this repairs. The result can alias the argument
        (shared objects, not copies): neither may be written to afterwards, so props stay immutable. */
    juce::var fillSchemaDefaults (const juce::var& value, const juce::var& schema, const SchemaContext& ctx);

    /** True when every option of the slot (anyOf branches, or the items of an array) is a $ref to a component. */
    bool isComponentOnlySlot (const juce::var& schema, const SchemaContext& ctx);

    /** True when the slot is an action position (spec 6.3): a `$ref` to an action name, or an anyOf of them. */
    bool isActionSlot (const juce::var& schema, const SchemaContext& ctx);

    /** True when the schema is `type: "array"`, directly or in every anyOf branch. */
    bool isListSchema (const juce::var& schema);
}
