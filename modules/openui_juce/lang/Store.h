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
        /** Writes the declared default and untouches the key. True when the stored value changed. */
        bool reset (const juce::String& name, const juce::var& declaredDefault);

        /** Names whose value the host owns: applyDefaults never writes them (set and reset still do). */
        void setHostOwned (std::set<juce::String> names)  { hostOwned = std::move (names); }
        bool isHostOwned (const juce::String& name) const  { return hostOwned.count (name) != 0; }

        /** True when `set` wrote this key (a person, an action, the host) and no `reset` came after. The mark persists across
            streams and patches, not just the current program. False for a key that is absent or holds only a declared
            default (applyDefaults does not touch). */
        bool isTouched (const juce::String& name) const  { return touched.count (name) != 0; }

        /** `{ "$name": value }` in first-written order. */
        juce::var values() const;

        /** Records a form field; form "" is page level. Re-setting a field updates it in place.
            False when the field already held this value and component type. */
        bool setField (const juce::String& form, const juce::String& field,
                       const juce::String& componentType, const juce::var& value);

        /** Records that a named form's field reads `$var` (an Input bound to it). The value is not
            copied: formState reads the var at event time, so @Reset and @Set show up by themselves.
            Page level (form "") needs no entry, the page `$variables` carry it. */
        void bindField (const juce::String& form, const juce::String& field,
                        const juce::String& componentType, const juce::String& var);

        /** Spec 6.3. Named form: `{ form: { field: { value, componentType } } }` (empty object if
            unknown). "": the `$variables` (plain values) then page-level fields. */
        juce::var formState (const juce::String& form) const;

    private:
        struct Field { juce::String form, name, componentType; juce::var value; juce::String boundVar; };

        void write (const juce::String& name, const juce::var& value);

        juce::NamedValueSet vars;
        std::set<juce::String> touched;
        std::set<juce::String> hostOwned;
        std::vector<Field> fields;
    };
}
