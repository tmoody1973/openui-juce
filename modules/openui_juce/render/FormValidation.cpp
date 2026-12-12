#include "FormValidation.h"
#include "../lang/Validation.h"

#include <algorithm>
#include <cmath>

namespace openui::render
{
    namespace
    {
        /** A rule's number the way JavaScript's template string prints it: 8 not 8.0. */
        juce::String formValidationNumber (const juce::var& number)
        {
            const double d = number;

            if (juce::exactlyEqual (d, std::floor (d)) && std::abs (d) < 1e15)
                return juce::String ((juce::int64) d);

            return juce::String (d);
        }
    }

    // Message text: thesysdev/openui, packages/lang-core/src/utils/validation.ts (builtInValidators)
    // at commit d347e541969ff2757e9f699977e5177bbfa3eb97. The reference's `required` also answers
    // "At least one option is required" for an object of booleans that are all false; the language
    // core's `required` rule (spec 5.4) is about emptiness only, so that wording is not reproduced.
    juce::String FormValidation::messageFor (const juce::String& rule, const juce::var& rules)
    {
        const auto arg = rules.getProperty (rule, juce::var());

        if (rule == "required")   return "This field is required";
        if (rule == "email")      return "Please enter a valid email";
        if (rule == "url")        return "Please enter a valid URL";
        if (rule == "numeric")    return "Must be a number";
        if (rule == "min")        return "Must be at least " + formValidationNumber (arg);
        if (rule == "max")        return "Must be no more than " + formValidationNumber (arg);
        if (rule == "minLength")  return "Must be at least " + formValidationNumber (arg) + " characters";
        if (rule == "maxLength")  return "Must be no more than " + formValidationNumber (arg) + " characters";

        return "Invalid format";   // `pattern`; firstFailingRule returns no other name
    }

    void FormValidation::registerField (const juce::String& name, juce::var rules,
                                        std::function<juce::var()> getValue,
                                        std::function<void (const juce::String&)> showError,
                                        const void* owner)
    {
        Field field { name, std::move (rules), std::move (getValue), std::move (showError), owner };

        for (auto& existing : fields)
        {
            if (existing.name == name && existing.owner == owner)
            {
                existing = std::move (field);
                return;
            }
        }

        fields.push_back (std::move (field));
    }

    void FormValidation::unregisterField (const juce::String& name, const void* owner)
    {
        std::erase_if (fields, [&] (const Field& f) { return f.name == name && f.owner == owner; });
    }

    bool FormValidation::validateForm()
    {
        // A copy of the vector, so a showError that unregisters a field cannot invalidate this loop's iterators. It does not
        // protect against an owner destroyed mid-loop: a later snapshot entry's callbacks would then dangle. showError
        // only sets error text on its own control and must not destroy any other.
        const auto snapshot = fields;
        bool allValid = true;

        for (size_t i = 0; i < snapshot.size(); ++i)
        {
            const auto& field = snapshot[i];
            const auto shadowed = std::any_of (snapshot.begin() + (std::ptrdiff_t) i + 1, snapshot.end(),
                                               [&] (const Field& later) { return later.name == field.name; });

            if (shadowed)
                continue;   // a newer field of the same name is the one checked

            const auto failing = lang::firstFailingRule (field.getValue ? field.getValue() : juce::var(), field.rules);
            allValid = allValid && ! failing.has_value();

            if (field.showError)
                field.showError (failing.has_value() ? messageFor (*failing, field.rules) : juce::String());
        }

        return allValid;
    }
}
