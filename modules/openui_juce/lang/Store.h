#pragma once

#include <juce_core/juce_core.h>
#include <set>
#include <vector>

namespace openui::lang
{
    /** Spec section 5: the flat `$name` -> value map of one rendered program, plus form fields.
        A key is "touched" once a person or the host sets it; an untouched key follows each new
        default, a touched key keeps its value until reset. Keys are never deleted. */
    class Store
    {
    public:
        /** `{ "$name": default }`: writes only untouched keys; never deletes. */
        void applyDefaults (const juce::var& defaults);

        /** Host state over the defaults (5.1); marks the keys touched. */
        void applyPersisted (const juce::var& saved);

        /** Void when unknown. */
        juce::var get (const juce::String& name) const;

        /** Marks the key touched. False when it already held this value (compared as JSON), so
            nothing changed. */
        bool set (const juce::String& name, const juce::var& value);
        void reset (const juce::String& name, const juce::var& declaredDefault);

        /** `{ "$name": value }` in first-written order. */
        juce::var values() const;

        /** Records a form field; form "" is page level. Re-setting a field updates it in place.
            False when the field already held this value and component type. */
        bool setField (const juce::String& form, const juce::String& field,
                       const juce::String& componentType, const juce::var& value);

        /** Spec 6.3. Named form: `{ form: { field: { value, componentType } } }` (empty object if
            unknown). "": the `$variables` (plain values) then page-level fields. */
        juce::var formState (const juce::String& form) const;

    private:
        struct Field { juce::String form, name, componentType; juce::var value; };

        void write (const juce::String& name, const juce::var& value);

        juce::NamedValueSet vars;
        std::set<juce::String> touched;
        std::vector<Field> fields;
    };
}
