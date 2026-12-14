#pragma once

#include "Ast.h"
#include "Evaluator.h"

namespace openui::lang::detail
{
    /** A value, and whether it is left out of an array / renders nothing (an unresolved
        reference, a dropped component, an inline Query; spec 2.3 and 8.4). */
    struct Result
    {
        juce::var value;
        bool omit = false;
    };

    /** Spec 8.3: fills the `message` and `hint` a diagnostic lacks (text for the model, never compared):
        a component's signature with required props starred, or the available component names. */
    Diagnostic describeDiagnostic (Diagnostic, const Library&);

    /** Checks call arguments against a library's params: component props (spec 8.2 and 8.4),
        custom function arguments (3.6) and library action arguments (6.3). The evaluator derives
        from it and supplies evaluation and the error list. */
    class ArgChecker
    {
    public:
        virtual ~ArgChecker() = default;

    protected:
        ArgChecker (const Library& l, bool streamEnded) : lib (l), ended (streamEnded) {}

        virtual Result eval (const Node&, bool valuePosition) = 0;
        virtual bool dependsOnRuntime (const Node&) = 0;
        virtual juce::String statementId() const = 0;   // the statement being evaluated
        virtual void addError (Diagnostic) = 0;

        /** Spec 8.4: positional args to props in schema order. */
        Result buildComponent (const CallSpec&, const Node& call);

        /** A call's arguments in param order, checked (spec 3.6); trailing left-out ones are trimmed. */
        struct CheckedArgs
        {
            juce::Array<juce::var> values;
            bool valid = true;   // false: a function call is null, a library action is inert
        };

        /** `strict` is spec 6.3 for library actions: any invalid argument makes the call invalid. */
        CheckedArgs checkArgs (const CallSpec&, const Node& call, bool strict);

        /** Spec 3.6: null unless every argument checks; a throw or a result that misfits `returns`
            reports `runtime-error` and gives null. `fn` is null when the host supplies none. */
        juce::var callFunction (const CallSpec&, const Node& call, const CustomFunction* fn);

        /** The ruling on review 1: an object, list, component call or action call has a kind fixed when parsed. */
        bool hasFixedKind (const Node&) const;
        bool isActionCall (const Node&) const;

        const Library& lib;

    private:
        void reportArg (const juce::String& code, const juce::String& component, const juce::String& path,
                        const juce::String& message = {});
        juce::var checkArg (const CallSpec&, const PropSpec&, bool given, bool runtime, const Result& arg, bool& callValid);
        bool componentOnlySlot (const PropSpec&) const;
        bool propFits (const CallSpec&, const PropSpec&, juce::var& value);
        juce::var listItems (const CallSpec&, const PropSpec&, const Node& list, std::vector<int>& sourceIndexes);
        bool itemFits (const CallSpec&, const PropSpec&, const juce::var& item, int index, bool checkContents);

        /** A list-of-lists component slot (Carousel's slides): inside an array an invalid component is left out and the
            rest of the array stays (spec 8.4; lang-core drops the element, not the array). Each dropped element is reported
            at `/prop/index/element`. Any other item comes back as it is. */
        juce::var dropMisfitElements (const CallSpec&, const PropSpec&, const juce::var& item, int index);

        const bool ended;
        int issues = 0;        // arguments reported so far, counted even while quiet
        bool quiet = false;    // spec 3.6: while streaming, call errors wait for the end
    };
}
