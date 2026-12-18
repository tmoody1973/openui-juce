#include "ArgCheck.h"
#include "Builtins.h"
#include "SlotCheck.h"
#include "Values.h"

namespace openui::lang::detail
{
    Diagnostic describeDiagnostic (Diagnostic d, const Library& lib)
    {
        const auto where = d.path.isEmpty() ? juce::String() : " \"" + d.path + "\"";

        if (d.message.isEmpty())
        {
            if (d.code == "missing-required")         d.message = "missing required field" + where;
            else if (d.code == "unknown-component")   d.message = "unknown component \"" + d.component + "\"";
            else if (d.code == "type-mismatch")       d.message = "value does not fit the schema" + where;
            else if (d.code == "unknown-function")    d.message = "Unknown function \"@" + d.component + "\": not a built-in or action step. The call evaluates to null";   // reference validation.ts
            else if (d.code == "excess-args")         d.message = "more arguments than " + d.component + " accepts";
            else                                      d.message = d.code + (d.component.isEmpty() ? juce::String() : " in " + d.component) + where;
        }

        if (d.hint.isEmpty())
        {
            if (const auto* spec = lib.findComponent (d.component))
            {
                juce::StringArray props;

                for (const auto& p : spec->props)
                    props.add (p.name + (p.required ? "*" : ""));

                d.hint = "Signature: " + spec->name + "(" + props.joinIntoString (", ") + "). * marks required";   // spec 8.3 example
            }
            else if (d.code == "unknown-function")
            {
                auto names = builtinFunctionNames();
                names.addArray (lib.functionNames());
                names.addArray (builtinActionNames());
                d.hint = "Available functions: " + names.joinIntoString (", ");   // the reference lists none; spec 8.3 asks for the available names
            }
            else if (d.code == "unknown-component")
            {
                d.hint = "Available components: " + lib.componentNames().joinIntoString (", ");
            }
        }

        return d;
    }

    void ArgChecker::reportArg (const juce::String& code, const juce::String& component, const juce::String& path,
                                const juce::String& message)
    {
        ++issues;

        if (quiet)
            return;

        Diagnostic d;
        d.source = code == "runtime-error" ? "runtime" : "parser";
        d.code = code;
        d.statementId = statementId();
        d.component = component;
        d.path = path;
        d.message = message;
        addError (std::move (d));
    }

    /** Spec 8.4: positional args to props in schema order. A required prop that is missing
        or null drops the component unless the schema has a default. A misfit (spec 8.2
        `type-mismatch`) takes the default, else an optional prop is left out and a required
        one drops the component. */
    Result ArgChecker::buildComponent (const CallSpec& spec, const Node& call)
    {
        juce::DynamicObject::Ptr component (new ComponentValue (spec.name, statementId()));

        if (call.children.size() > spec.props.size())
            reportArg ("excess-args", spec.name, {});

        for (size_t i = 0; i < spec.props.size(); ++i)
        {
            const auto& prop = spec.props[i];
            const bool given = i < call.children.size();
            juce::var value;
            bool misfit = false;

            if (given)
            {
                const auto& arg = *call.children[i];

                if (prop.bindable && arg.kind == Node::Kind::StateRef)
                    value = new BindingValue (arg.name);   // a binding fits a bindable prop (design 6.2)
                else if (arg.kind == Node::Kind::Array && isListSchema (prop.schema))
                    // `component` is created above in this call, so writing to it is safe (m3-rulings.md Ruling 9).
                    value = listItems (spec, prop, arg, static_cast<ComponentValue&> (*component).slotSourceIndex[prop.name]);
                else if (auto r = eval (arg, true); ! r.omit)
                {
                    value = r.value;
                    // A written value's kind is fixed even when its contents read runtime (ruling on review 1).
                    misfit = ! isNull (value) && (dependsOnRuntime (arg) ? hasFixedKind (arg) && ! fitsSlotKind (value, prop.schema, lib.schema(), componentOnlySlot (prop))
                                                                          : ! propFits (spec, prop, value));
                }
            }

            if (misfit)
            {
                reportArg ("type-mismatch", spec.name, "/" + prop.name);

                if (prop.schema.hasProperty ("default"))
                    value = prop.schema["default"];
                else if (prop.required)
                    return { {}, true };
                else
                    continue;
            }

            if (isNull (value) && prop.required)
            {
                if (! prop.schema.hasProperty ("default"))
                {
                    reportArg (given ? "null-required" : "missing-required", spec.name, "/" + prop.name);
                    return { {}, true };
                }

                value = prop.schema["default"];
            }

            if (! isNull (value))
                component->setProperty (prop.name, fillSchemaDefaults (value, prop.schema, lib.schema()));   // spec 8.2, at every depth
        }

        return { component.get() };
    }

    ArgChecker::CheckedArgs ArgChecker::checkArgs (const CallSpec& spec, const Node& call, bool strict)
    {
        CheckedArgs checked;
        quiet = ! ended;

        if (call.children.size() > spec.props.size())
            reportArg ("excess-args", spec.name, {});   // dropped; never makes an action inert

        quiet = false;

        for (size_t i = 0; i < spec.props.size(); ++i)
        {
            const bool given = i < call.children.size();
            const bool runtime = given && dependsOnRuntime (*call.children[i]);
            const auto arg = given ? eval (*call.children[i], false) : Result { {}, true };

            const auto before = issues;
            quiet = ! ended;   // checked only after evaluating, so errors inside the argument report as usual
            checked.values.add (checkArg (spec, spec.props[i], given, runtime, arg, checked.valid));
            quiet = false;

            if (strict && issues != before)
                checked.valid = false;   // spec 6.3: any invalid argument makes the action do nothing
        }

        while (! checked.values.isEmpty() && isNull (checked.values.getLast()))
            checked.values.removeLast();

        return checked;
    }

    /** One argument of spec 3.6: the value passed, its default, or void when left out. A literal is
        checked as written (`type-mismatch`); a value known only at run time reports `runtime-error`. */
    juce::var ArgChecker::checkArg (const CallSpec& spec, const PropSpec& param, bool given, bool runtime,
                                    const Result& arg, bool& callValid)
    {
        const auto path = "/" + param.name;
        const bool hasDefault = param.schema.hasProperty ("default");
        auto value = arg.omit ? juce::var() : arg.value;

        if (! isNull (value))
        {
            if (runtime ? fitsSlot (value, param.schema, lib.schema(), componentOnlySlot (param), ended)
                        : propFits (spec, param, value))
                return fillSchemaDefaults (value, param.schema, lib.schema());

            reportArg (runtime ? "runtime-error" : "type-mismatch", spec.name, path);
        }
        else if (param.required && ! hasDefault)
        {
            // A literal absence or null is reported; a null known only at run time (an unset
            // $variable, an unresolved reference) makes the call null with no error.
            if (! given)
                reportArg ("missing-required", spec.name, path);
            else if (! runtime && ! arg.omit)
                reportArg ("null-required", spec.name, path);

            callValid = false;
            return {};
        }

        if (hasDefault)
            return param.schema["default"];

        if (param.required)
            callValid = false;   // a required misfit with no default

        return {};
    }

    juce::var ArgChecker::callFunction (const CallSpec& spec, const Node& call, const CustomFunction* fn)
    {
        const auto args = checkArgs (spec, call, false);

        if (! args.valid || fn == nullptr)
            return {};

        juce::var result;
        juce::String failure;

        try
        {
            result = (*fn) (args.values);
        }
        catch (const std::exception& e)
        {
            failure = juce::String ("the function threw: ") + e.what();
        }
        catch (...)
        {
            failure = "the function threw";   // spec 3.6: any throw is a runtime-error and null
        }

        if (failure.isEmpty() && ! isNull (result) && spec.returns.isObject() && ! fitsSchema (result, spec.returns, lib.schema()))
            failure = "the result does not match returns";

        if (failure.isEmpty())
            return spec.returns.isObject() ? fillSchemaDefaults (result, spec.returns, lib.schema()) : result;

        quiet = ! ended;
        reportArg ("runtime-error", spec.name, {}, failure);
        quiet = false;
        return {};
    }

    bool ArgChecker::componentOnlySlot (const PropSpec& prop) const  { return isComponentOnlySlot (prop.schema, lib.schema()); }

    /** Checks a given, non-null, fixed value against its prop. A list prop keeps its fitting
        items, reporting each misfit; false means the whole value misfits. */
    bool ArgChecker::propFits (const CallSpec& spec, const PropSpec& prop, juce::var& value)
    {
        if (! isListSchema (prop.schema))
            return fitsSlot (value, prop.schema, lib.schema(), componentOnlySlot (prop), ended);

        const auto* items = value.getArray();

        if (items == nullptr)
            return false;   // spec 8.4: a list prop needs [...]

        juce::Array<juce::var> kept;

        for (int i = 0; i < items->size(); ++i)
            if (const auto item = dropMisfitElements (spec, prop, items->getReference (i), i); itemFits (spec, prop, item, i, true))
                kept.add (item);

        value = kept;
        return true;
    }

    /** A list prop written as `[...]`: each item is evaluated and checked on its own, so a
        misfit is reported at its written index. An item that reads runtime has only its kind
        checked, and only when it is written as an object, list, component or action.
        Unresolved and dropped items are left out silently; explicit null is kept (spec 8.4). */
    juce::var ArgChecker::listItems (const CallSpec& spec, const PropSpec& prop, const Node& list, std::vector<int>& sourceIndexes)
    {
        juce::Array<juce::var> kept;
        sourceIndexes.clear();

        for (size_t i = 0; i < list.children.size(); ++i)
        {
            const auto& item = *list.children[i];
            const bool runtime = dependsOnRuntime (item);

            if (auto r = eval (item, true); ! r.omit)
            {
                const auto value = runtime ? r.value : dropMisfitElements (spec, prop, r.value, (int) i);

                if (! ((runtime && ! hasFixedKind (item)) || itemFits (spec, prop, value, (int) i, ! runtime)))
                    continue;

                kept.add (tagSourceIndex (value, i));
                sourceIndexes.push_back ((int) i);   // every kept item, components or not (m3-rulings.md Ruling 9)
            }
        }

        return kept;
    }

    juce::var ArgChecker::dropMisfitElements (const CallSpec& spec, const PropSpec& prop, const juce::var& item, int index)
    {
        const auto* elements = item.getArray();

        // ponytail: one level of nesting, which is all the standard library has (Carousel); deeper lists stay all-or-nothing
        if (elements == nullptr || ! componentOnlySlot (prop) || ! isListSchema (prop.schema["items"]))
            return item;

        juce::Array<juce::var> kept;

        for (int j = 0; j < elements->size(); ++j)
        {
            const auto& element = elements->getReference (j);

            if (element.isVoid() || asComponent (element) != nullptr)
                kept.add (element);
            else
                reportArg ("type-mismatch", spec.name, "/" + prop.name + "/" + juce::String (index) + "/" + juce::String (j));
        }

        return kept.size() == elements->size() ? item : juce::var (kept);
    }

    bool ArgChecker::itemFits (const CallSpec& spec, const PropSpec& prop, const juce::var& item, int index, bool checkContents)
    {
        const auto schema = prop.schema["items"];
        const bool componentOnly = componentOnlySlot (prop);

        if (isNull (item) || (checkContents ? fitsSlot (item, schema, lib.schema(), componentOnly, ended)
                                            : fitsSlotKind (item, schema, lib.schema(), componentOnly)))
            return true;

        reportArg ("type-mismatch", spec.name, "/" + prop.name + "/" + juce::String (index));
        return false;
    }

    bool ArgChecker::hasFixedKind (const Node& n) const
    {
        return n.kind == Node::Kind::Object || n.kind == Node::Kind::Array
            || (n.kind == Node::Kind::Call && (! n.atCall || isActionCall (n)));
    }

    bool ArgChecker::isActionCall (const Node& n) const
    {
        return n.kind == Node::Kind::Call
            && (n.name == "Action" || (n.atCall && (isBuiltinAction (n.name) || lib.findAction (n.name) != nullptr)));
    }
}
