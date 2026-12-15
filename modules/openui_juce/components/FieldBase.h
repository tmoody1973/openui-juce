#pragma once

#include "Standard.h"
#include "../lang/Validation.h"

#include <utility>

// What every form field control shares (Task 9 built it inside TextFields.cpp; Task 10 moved it here so the
// choice controls and the slider can use it. The Input, TextArea and Select behaviour is unchanged).
//
// A field control is a RenderedComponent that is also a FormFieldStatus. This base owns: where the value is
// written (a bound `$var`, or the form field), re-registering the field when its binding or form changes,
// the validation registration (only after the stream ends, only with rules, owned by this control), the
// error, and the FormControl notification.
//
// CHANGES from Task 9's file-local class (the only ones):
//   - the value is a juce::var, not a String (a checkbox group's value is an object, a slider's an array):
//     `shownText` became `shownValue`, `applyIncoming (String)` became `applyIncoming (var)`, `write (String)`
//     became `write (var)`; Input, TextArea and Select convert with `fieldText`;
//   - `validationValue()`: what validation checks; by default `shownValue()`;
//   - there is no default write (m3-rulings.md Ruling 16): a control SHOWS its default while the store has no entry and writes
//     nothing at mount, as Task 9's Input does; validation checks what is shown.
//
// HELD TEXT (m3-rulings.md Ruling 24). While the field's own statement (ComponentValue::statementId) is open, a person's edits stay in
// the widget and are written once, when the statement closes, to the final name and binding. Consequences: held text is
// dropped if the component is destroyed while its statement is open (it has no final identity, so there is nowhere
// correct to write it); an @Reset during the open window does not clear it, the held typing wins on close, as m3-rulings.md Ruling 23
// says (a person's typing beats a model default).
//
// READING WHILE OPEN (m3-rulings.md Ruling 24a). While the statement is open the control also reads nothing from the store (no value
// under a half-written `$var` or field name): it shows what the person typed, else its own default. "Its own default"
// is NOT the same for every control, and that is deliberate (no behaviour change in the fix round):
//   - an unbound Input, TextArea or Select reads `incomingValue()`, which returns void while open, so they show EMPTY
//     (their default is not shown until the statement closes);
//   - the choice controls (Choices, ChoicePills) and the Slider show their written default while open
//     (SliderComponent.cpp:343, ChoicePills.cpp:339), because they have no empty state to fall back to.
// So in one half-streamed form a text box can be blank while a slider already shows its default.

namespace openui::render
{
    /** parseStructuredRules: an object (not a list) with at least one rule that is not false or null. */
    inline bool fieldHasRules (const juce::var& rules)
    {
        auto* object = rules.getDynamicObject();

        if (object == nullptr || rules.isArray())
            return false;

        for (const auto& rule : object->getProperties())
            if (! (rule.value.isVoid() || rule.value.isUndefined() || (rule.value.isBool() && ! (bool) rule.value)))
                return true;

        return false;
    }

    /** The store's `{ value, componentType }` for a field, or void when it has never been written.
        A control rebuilt after a type change has written nothing, but its field has an entry. */
    inline juce::var fieldEntry (const lang::Runtime& runtime, const juce::String& form, const juce::String& name)
    {
        if (name.isEmpty())
            return {};

        const auto all = runtime.store().formState (form);
        return form.isEmpty() ? all[juce::Identifier (name)] : all[juce::Identifier (form)][juce::Identifier (name)];
    }

    /** The value the store holds for an unbound field, or void when it has never been written. */
    inline juce::var fieldStoredValue (const lang::Runtime& runtime, const juce::String& form, const juce::String& name)
    {
        const auto entry = fieldEntry (runtime, form, name);
        return entry.getDynamicObject() != nullptr ? entry["value"] : juce::var();
    }

    /** Display text for a value: the language's own ECMA ToString (null and void are empty). One helper for every
        label, title and field text, so 5 shows "5" (not juce's "5.0") and NaN, which juce::var::toString() would
        cast to int (undefined, juce_String.cpp:2281), shows "NaN". */
    inline juce::String fieldText (const juce::var& v)
    {
        return lang::toJsString (v);
    }

    //==========================================================================
    /** What Input, TextArea, Select, the choice controls and the slider share. */
    class FieldBase : public RenderedComponent, public FormFieldStatus
    {
    public:
        explicit FieldBase (juce::String type) : componentType (std::move (type)) {}
        ~FieldBase() override  { leaveValidation(); }

        void update (const ComponentProps& p, const RenderContext& ctx) override
        {
            const auto newName = lang::toJsString (p.props["name"]);
            const auto it = p.bindings.find ("value");
            auto newVar = it != p.bindings.end() ? it->second : juce::String();

            // m3-rulings.md Ruling 24: while this field's own statement is open its name and binding may be half-written, so the person's
            // edits stay in the widget and nothing is registered under a partial identity. When the statement closes, the edits
            // made meanwhile are written once to the final identity: a `$var` nobody wrote takes them (a touched one wins);
            // an unbound field gets its form field under its final name.
            auto carryingVar = false;

            if (ctx.statementOpen)
            {
                // A held edit is not undone by what the store says (applyIncoming is skipped below); the rest is Task 9's.
            }
            else if (held)
            {
                held = false;
                written = true;

                if (ctx.runtime != nullptr && newName.isNotEmpty())
                {
                    if (newVar.isNotEmpty())
                    {
                        if (! ctx.runtime->store().isTouched (newVar))
                        {
                            ctx.runtime->carryField (ctx.formName, newName, componentType, newVar, shownValue());
                            carryingVar = true;   // the variable holds the old value until the carry settles after this pass
                        }
                        else
                        {
                            ctx.runtime->bindField (ctx.formName, newName, componentType, newVar, {});   // the variable wins
                        }
                    }
                    else
                    {
                        ctx.runtime->bindField (ctx.formName, newName, componentType, {}, shownValue());
                    }
                }
            }
            else if (newName != name)
            {
                written = false;   // another field: it has written nothing yet
            }
            else if (ctx.runtime != nullptr && (ctx.formName != form || newVar != boundVar)
                     && (written || fieldEntry (*ctx.runtime, form, name).getDynamicObject() != nullptr))
            {
                ctx.runtime->bindField (ctx.formName, name, componentType, newVar, shownValue());   // the carry
            }

            runtime = ctx.runtime;
            streaming = ctx.streaming;
            name = newName;
            form = ctx.formName;
            boundVar = newVar;
            rules = p.props["rules"];
            syncValidation (ctx.validation);
            applyProps (p.props);

            statementOpen = ctx.statementOpen;

            if (runtime != nullptr && ! carryingVar && ! (held && statementOpen))
                applyIncoming (incomingValue (p.props));

            notifyIfChanged();
        }

        juce::String fieldError() const override  { return error; }
        bool fieldRequired() const override        { return rules["required"].isBool() && (bool) rules["required"]; }

    protected:
        /** The Panel's runtime and the enclosing form's name, for a control that dispatches a link click (Task 2.4). */
        lang::Runtime* hostRuntime() const noexcept       { return runtime; }
        const juce::String& hostForm() const noexcept     { return form; }

        virtual void applyProps (const juce::var& props) = 0;
        /** Shows the store's value (void: none) unless a person's edit has not reached the store yet. */
        virtual void applyIncoming (const juce::var& value) = 0;
        /** What the field shows now; a rebind carries it. */
        virtual juce::var shownValue() const = 0;
        /** What validation checks. */
        virtual juce::var validationValue() const  { return shownValue(); }

        bool hasRules() const        { return fieldHasRules (rules); }
        bool isStreaming() const     { return streaming; }

        /** Whether the value `applyIncoming` was handed is stored: an unbound field has an entry, a bound one a value. */
        bool hasStoredValue (const juce::var& incoming) const  { return boundVar.isNotEmpty() ? ! incoming.isVoid() : storeHasEntry(); }

        /** An unbound field has an entry in the store (a person or an earlier control wrote it), even when that entry's
            value is void. A bound field has none of its own. */
        bool storeHasEntry() const
        {
            return runtime != nullptr && ! statementOpen && boundVar.isEmpty() && fieldEntry (*runtime, form, name).getDynamicObject() != nullptr;
        }

        /** A person changed the value to `value` (already known to differ from the store's). */
        void write (const juce::var& value)
        {
            if (statementOpen)
            {
                held = true;   // m3-rulings.md Ruling 24: no name or binding is final yet; update() writes it when the statement closes
                return;
            }

            if (runtime == nullptr || name.isEmpty())
                return;

            written = true;
            auto* rt = runtime;   // copies first: nothing of this is touched after the writes
            const auto f = form, n = name, type = componentType, var = boundVar;

            if (var.isNotEmpty())
            {
                rt->bindField (f, n, type, var, {});   // m3-rulings.md Ruling 7: the form reads the var at event time
                rt->setState (var, value);
            }
            else
            {
                rt->setPlainField (f, n, type, value);   // not setFieldValue: no tree-wide lookup by name
            }
        }

        /** validateField: the first failing rule's message, or no error. */
        void validateNow()
        {
            if (streaming || validation == nullptr || ! hasRules())
                return;

            const auto failing = lang::firstFailingRule (validationValue(), rules);
            setError (failing ? FormValidation::messageFor (*failing, rules) : juce::String());
        }

        void clearError()  { setError ({}); }

    private:
        juce::var incomingValue (const juce::var& props) const
        {
            if (statementOpen)
                return {};   // m3-rulings.md Ruling 24a: no read under a half-written name or binding; the control's own default shows

            if (boundVar.isNotEmpty())
                return props["value"];   // the reconciler put the variable's value here

            const auto stored = fieldStoredValue (*runtime, form, name);
            return stored.isVoid() ? props["value"] : stored;
        }

        /** Register with the form's validation only after the stream ends, with rules (Input:28-34). */
        void syncValidation (FormValidation* group)
        {
            const auto wanted = ! streaming && group != nullptr && hasRules() && name.isNotEmpty();
            const auto rulesText = juce::JSON::toString (rules, true);

            if (wanted && group == validation && name == registeredName && rulesText == registeredRules)
                return;

            leaveValidation();

            if (! wanted)
                return;

            validation = group;
            registeredName = name;
            registeredRules = rulesText;
            group->registerField (name, rules,
                                  [this] { return validationValue(); },
                                  [this] (const juce::String& message) { setError (message); },
                                  this);
        }

        void leaveValidation()
        {
            if (validation != nullptr)
                validation->unregisterField (registeredName, this);

            validation = nullptr;
            registeredName = {};
            registeredRules = {};
        }

        void setError (const juce::String& message)
        {
            error = message;
            notifyIfChanged();
        }

        void notifyIfChanged()
        {
            const auto required = fieldRequired();

            if (error == shownError && required == shownRequired)
                return;

            shownError = error;
            shownRequired = required;

            if (auto* control = findParentComponentOfClass<FormFieldObserver>())
                control->fieldStatusChanged();
        }

        const juce::String componentType;
        lang::Runtime* runtime = nullptr;
        FormValidation* validation = nullptr;   // the group this field is registered with
        juce::String name, form, boundVar, registeredName, registeredRules, error, shownError;
        juce::var rules;
        bool streaming = false, written = false, held = false, statementOpen = false, shownRequired = false;
    };
}
