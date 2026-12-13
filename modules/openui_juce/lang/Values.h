#pragma once

#include <juce_core/juce_core.h>
#include <map>
#include <memory>
#include <vector>

namespace openui::lang
{
    /** A rendered component: props are the object's properties, in schema order. */
    class ComponentValue final : public juce::DynamicObject
    {
    public:
        ComponentValue (juce::String typeName, juce::String statement)
            : type (std::move (typeName)), statementId (std::move (statement)) {}

        const juce::String type, statementId;
        int sourceIndex = -1;   // position in an inline list literal, as written; -1 elsewhere (design 6.4)
        juce::String name;   // set when this component is the whole value of statement `name` (spec 9.2)

        /** m3-rulings.md Ruling 9: for each list prop built from a list literal, the written index of every kept
            item, by evaluated position. Not serialized. Written only on a fresh component. */
        std::map<juce::String, std::vector<int>> slotSourceIndex;
    };

    /** A two-way binding of a prop to a state variable (`{ "$binding": "$name" }`). */
    class BindingValue final : public juce::DynamicObject
    {
    public:
        explicit BindingValue (juce::String stateName) : target (std::move (stateName)) {}
        const juce::String target;
    };

    struct Node;

    /** One action of spec 6.3, as the fixtures README summarizes it. */
    struct ActionStep
    {
        juce::String action;                // "Set", "Reset", "Run", "ToAssistant", "OpenUrl", or a library action name
        juce::Array<juce::var> args;        // canonical args, evaluated with the tree (README: Set → [target, value], Run → [statementId], Reset → targets)
        juce::StringArray targets;          // Set: one "$name"; Reset: "$names"; Run: one statement name
        std::shared_ptr<const Node> value;  // Set only: a deep copy (Node::cloneWith) with each @Each loop variable in scope replaced by a literal of its element
        bool inert = false;                 // a library action with an invalid argument: does nothing (spec 6.3)
    };

    /** An `Action`: every action call is one of one step; `Action([...])` holds several (spec 6.3). */
    class ActionValue final : public juce::DynamicObject
    {
    public:
        std::vector<ActionStep> steps;
    };

    const ComponentValue* asComponent (const juce::var&);

    /** The item to keep in a list literal at `index`. An untagged inline component is tagged in
        place; one already tagged with another index (a memoised array element reached again
        through `a[1]`) is shallow-copied so the original keeps its own index. A named statement's
        shared component (`name` set) and a non-component come back untouched. */
    inline juce::var tagSourceIndex (const juce::var& v, size_t index)
    {
        auto* c = dynamic_cast<ComponentValue*> (v.getDynamicObject());

        if (c == nullptr || c->name.isNotEmpty() || c->sourceIndex == (int) index)
            return v;

        if (c->sourceIndex < 0)
        {
            c->sourceIndex = (int) index;
            return v;
        }

        juce::DynamicObject::Ptr copy (new ComponentValue (c->type, c->statementId));
        copy->getProperties() = c->getProperties();
        static_cast<ComponentValue&> (*copy).sourceIndex = (int) index;
        static_cast<ComponentValue&> (*copy).slotSourceIndex = c->slotSourceIndex;
        return copy.get();
    }

    const BindingValue* asBinding (const juce::var&);
    const ActionValue* asAction (const juce::var&);

    /** Spec 6.2: what a Mutation reference reads, `{ status, data, error }`. */
    juce::var mutationResult (const juce::String& status, const juce::var& data = {}, const juce::var& error = {});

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
