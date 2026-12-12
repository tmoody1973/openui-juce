#pragma once

#include <juce_core/juce_core.h>
#include <functional>
#include <vector>

namespace openui::render
{
    /** Spec 5.4 for one form: the fields that have `rules`, checked together when the host asks. One group per Form; a field outside a form has none.

        `getValue` and `showError` are host functions: they must be pure in the sense that they
        read or write the one control they belong to and nothing else (no re-entry into this
        group, no ownership of the group). They run on the message thread. */
    class FormValidation
    {
    public:
        /** Adds a field, or replaces the one `owner` registered under `name`. `rules` is the Input's
            `rules` object, for example `{ "required": true, "minLength": 3 }`. Two owners may register
            the same name: only the newer one is checked (the reference keys fields by name), and when
            it unregisters the older one is checked again. */
        void registerField (const juce::String& name, juce::var rules,
                            std::function<juce::var()> getValue,
                            std::function<void (const juce::String&)> showError,
                            const void* owner = nullptr);

        /** Removes what `owner` registered under `name`. */
        void unregisterField (const juce::String& name, const void* owner = nullptr);

        /** Runs `lang::firstFailingRule` on every field (none is skipped after a failure), shows
            each field's error (`""` clears it) and returns true only when every field passes. */
        bool validateForm();

        /** The message for a failed rule, with the text of the reference library
            (thesysdev/openui @ d347e541, packages/lang-core/src/utils/validation.ts). */
        static juce::String messageFor (const juce::String& rule, const juce::var& rules);

    private:
        struct Field
        {
            juce::String name;
            juce::var rules;
            std::function<juce::var()> getValue;
            std::function<void (const juce::String&)> showError;
            const void* owner = nullptr;
        };

        std::vector<Field> fields;
    };
}
