#pragma once

#include <juce_core/juce_core.h>

namespace openui::lang
{
    /** A rendered component: props are the object's properties, in schema order. */
    class ComponentValue final : public juce::DynamicObject
    {
    public:
        ComponentValue (juce::String typeName, juce::String statement)
            : type (std::move (typeName)), statementId (std::move (statement)) {}

        const juce::String type, statementId;
        juce::String name;   // set when this component is the whole value of statement `name` (spec 9.2)
    };

    /** A two-way binding of a prop to a state variable (`{ "$binding": "$name" }`). */
    class BindingValue final : public juce::DynamicObject
    {
    public:
        explicit BindingValue (juce::String stateName) : target (std::move (stateName)) {}
        const juce::String target;
    };

    const ComponentValue* asComponent (const juce::var&);
    const BindingValue* asBinding (const juce::var&);

    bool isNumber (const juce::var&);
    bool isNull (const juce::var&);

    /** Spec 3.1 toNumber: numbers, parsed strings (else 0), true is 1, anything else 0. Never NaN. */
    double toNumber (const juce::var&);

    /** ECMA-262 StringToNumber: may be NaN. */
    double stringToNumber (const juce::String&);

    /** ECMA-262 ToBoolean. */
    bool isTruthy (const juce::var&);

    /** ECMA-262 IsLooselyEqual. */
    bool looselyEquals (const juce::var&, const juce::var&);

    /** ECMA-262 ToString, except null is "" (spec 3.2, `+`). */
    juce::String toJsString (const juce::var&);
}
