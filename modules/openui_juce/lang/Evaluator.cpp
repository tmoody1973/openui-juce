#include "Evaluator.h"
#include "Builtins.h"
#include "Values.h"

#include <cmath>
#include <set>

namespace openui::lang
{
    namespace
    {
        /** A value, and whether it is left out of an array / renders nothing (an unresolved
            reference, a dropped component, an inline Query; spec 2.3 and 8.4). */
        struct Result
        {
            juce::var value;
            bool omit = false;
        };

        constexpr size_t maxReferenceDepth = 256;     // ponytail: bounds a ref chain; deeper reads as null
        constexpr int maxEvaluationDepth = 512;        // nested evaluation frames before a runtime-error (stack safety)
        constexpr long maxEvaluationSteps = 1000000;   // bounds re-evaluation of uncached cyclic statements

        juce::var idleMutation()
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("status", "idle");
            o->setProperty ("data", {});
            o->setProperty ("error", {});
            return o;
        }

        /** Calls `fn` on every node of the tree. */
        template <typename Fn>
        void walk (const Node& node, Fn&& fn)
        {
            fn (node);

            for (const auto& child : node.children)
                walk (*child, fn);
        }

        class Evaluator
        {
        public:
            Evaluator (const ProgramSnapshot& s, const Library& l, const FunctionMap& f)
                : snap (s), lib (l), functions (f)
            {
                for (const auto* statement : snap.statements)
                    byName[statement->name] = statement;
            }

            Evaluated run()
            {
                out.incomplete = snap.incomplete;
                out.state = stateDefaults();
                memo.clear();   // defaults saw later $variables as null; rendering must not reuse those results

                if (snap.statements.empty())
                {
                    if (snap.ended && snap.hasText)
                        report ("parse-failed");

                    return std::move (out);
                }

                bool fallback = false;
                const auto* entry = findEntry (fallback);

                if (entry != nullptr)
                {
                    out.entry = entry->name;
                    stack.push_back (entry->name);
                    const auto rendered = evalStatement (*entry, true);
                    stack.pop_back();

                    if (asComponent (rendered.value) != nullptr)
                    {
                        out.root = rendered.value;

                        if (fallback && snap.ended)
                            report ("no-root", entry->name, true);
                    }
                    else if (snap.ended)
                    {
                        report ("no-root", entry->name);
                    }
                }
                else if (snap.ended)
                {
                    report ("no-root");
                }

                collectReferences (entry);
                return std::move (out);
            }

        private:
            //==============================================================================
            const Statement* findEntry (bool& fallback) const
            {
                if (const auto it = byName.find ("root"); it != byName.end())
                    return it->second;

                fallback = true;

                for (const auto* s : snap.statements)
                    if (s->kind == Statement::Kind::Value && s->value->kind == Node::Kind::Call && ! s->value->atCall
                        && lib.rootComponent().isNotEmpty() && s->value->name == lib.rootComponent())
                        return s;

                return nullptr;
            }

            /** Spec 2.1: defaults in order, each seeing those above; undeclared `$names` are null. */
            juce::var stateDefaults()
            {
                state = new juce::DynamicObject();

                for (const auto* s : snap.statements)
                {
                    if (s->kind != Statement::Kind::State)
                        continue;

                    stack.push_back (s->name);
                    state->setProperty (s->name, onlyBuiltinCalls (*s->value) ? eval (*s->value, false).value : juce::var());
                    stack.pop_back();
                }

                for (const auto* s : snap.statements)
                    walk (*s->value, [this] (const Node& n)
                    {
                        if ((n.kind == Node::Kind::StateRef || n.kind == Node::Kind::Assign) && ! state->hasProperty (n.name))
                            state->setProperty (n.name, {});
                    });

                return state.get();
            }

            static bool onlyBuiltinCalls (const Node& node)
            {
                bool ok = true;
                walk (node, [&ok] (const Node& n) { ok = ok && ! (n.kind == Node::Kind::Call && n.atCall && ! isBuiltinFunction (n.name)); });
                return ok;
            }

            /** Spec 2.3: unresolved names and orphans, by walking references from the entry and
                from state, query and mutation statements (both ternary branches count). */
            void collectReferences (const Statement* entry)
            {
                std::set<juce::String> reached, done, unresolved;
                std::vector<juce::String> path;

                std::function<void (const Statement&)> visit = [&] (const Statement& s)
                {
                    if (path.size() > maxReferenceDepth)
                        return;

                    path.push_back (s.name);

                    walk (*s.value, [&] (const Node& n)
                    {
                        if (n.kind != Node::Kind::Ref)
                            return;

                        const auto it = byName.find (n.name);

                        if (it == byName.end() || std::find (path.begin(), path.end(), n.name) != path.end())
                        {
                            unresolved.insert (n.name);
                            return;
                        }

                        reached.insert (n.name);

                        if (done.count (n.name) == 0)
                            visit (*it->second);
                    });

                    path.pop_back();
                    done.insert (s.name);
                };

                if (entry != nullptr)
                    visit (*entry);

                for (const auto* s : snap.statements)
                    if (s->kind != Statement::Kind::Value && done.count (s->name) == 0)
                        visit (*s);

                unresolved.insert (cycleCuts.begin(), cycleCuts.end());

                for (const auto& name : unresolved)
                    out.unresolved.add (name);

                if (entry != nullptr)
                    for (const auto* s : snap.statements)
                        if (s != entry && s->kind == Statement::Kind::Value && reached.count (s->name) == 0)
                            out.orphans.add (s->name);
            }

            //==============================================================================
            void report (const juce::String& code, const juce::String& statementId, bool warning = false, const juce::String& component = {})
            {
                Diagnostic d;
                d.source = "parser";
                d.code = code;
                d.statementId = statementId;
                d.component = component;
                d.warning = warning;
                out.errors.push_back (std::move (d));
            }

            void report (const juce::String& code)  { report (code, stack.empty() ? juce::String() : stack.back()); }

            Result evalStatement (const Statement& s, bool valuePosition)
            {
                if (s.kind == Statement::Kind::Mutation)
                    return { idleMutation() };

                if (s.kind == Statement::Kind::Query)   // no query has returned: read its defaults
                    return { s.value->children.size() > 2 ? eval (*s.value->children[2], false).value : juce::var() };

                auto result = eval (*s.value, valuePosition);

                if (auto* c = dynamic_cast<ComponentValue*> (result.value.getDynamicObject()); c != nullptr && c->statementId == s.name)
                    c->name = s.name;

                return result;
            }

            Result evalRef (const juce::String& name, bool valuePosition)
            {
                const auto it = byName.find (name);

                if (it == byName.end())
                    return { {}, true };

                const bool closesCycle = std::find (stack.begin(), stack.end(), name) != stack.end();

                if (closesCycle || stack.size() > maxReferenceDepth)
                {
                    cut = true;   // the result now depends on the path taken: never cache what contains it

                    if (closesCycle)
                        cycleCuts.insert (name);

                    return { {}, true };
                }

                if (const auto cached = memo.find (name); cached != memo.end())
                    return cached->second;

                // Spec 2.3: a statement referenced from two places is evaluated separately at each.
                // A result is cached only when no cycle cut or limit shaped it.
                const bool outer = std::exchange (cut, false);
                stack.push_back (name);
                auto result = evalStatement (*it->second, valuePosition);
                stack.pop_back();
                const bool inner = cut;
                cut = outer || inner;

                if (! inner)
                    memo[name] = result;

                return result;
            }

            /** Every evaluation goes through here: bounds nesting (stack safety) and total work. */
            Result eval (const Node& n, bool valuePosition)
            {
                if (evalDepth >= maxEvaluationDepth || ++steps > maxEvaluationSteps)
                {
                    cut = true;

                    if (! limitReported)
                    {
                        limitReported = true;
                        report ("runtime-error");
                        out.errors.back().source = "runtime";
                        out.errors.back().message = "evaluation too deep or too long";
                    }

                    return {};
                }

                ++evalDepth;
                auto result = evalNode (n, valuePosition);
                --evalDepth;
                return result;
            }

            Result evalNode (const Node& n, bool valuePosition)
            {
                switch (n.kind)
                {
                    case Node::Kind::Literal:   return { n.value };
                    case Node::Kind::Array:     return { evalArray (n) };
                    case Node::Kind::Object:    return { evalObject (n) };
                    case Node::Kind::Ref:       return evalRef (n.name, valuePosition);
                    case Node::Kind::StateRef:  return { state->getProperty (n.name) };
                    case Node::Kind::Assign:    return { new BindingValue (n.name) };
                    case Node::Kind::Call:      return evalCall (n, valuePosition);
                    case Node::Kind::Member:    return { member (eval (*n.children[0], false).value, n.name) };
                    case Node::Kind::Index:     return { index (eval (*n.children[0], false).value, eval (*n.children[1], false).value) };
                    case Node::Kind::Unary:     return { unary (n) };
                    case Node::Kind::Binary:    return { binary (n) };
                    case Node::Kind::Ternary:
                        return eval (*n.children[isTruthy (eval (*n.children[0], false).value) ? 1 : 2], false);
                }

                return {};
            }

            juce::var evalArray (const Node& n)
            {
                juce::Array<juce::var> items;

                for (const auto& child : n.children)
                    if (auto r = eval (*child, true); ! r.omit)
                        items.add (r.value);

                return items;
            }

            juce::var evalObject (const Node& n)
            {
                auto* o = new juce::DynamicObject();

                for (size_t i = 0; i < n.children.size(); ++i)
                    o->setProperty (n.keys[(int) i].isEmpty() ? juce::String ("?") : n.keys[(int) i], eval (*n.children[i], false).value);

                return o;
            }

            /** One element's field: an object's property, or an array's element at a digit key. */
            static juce::var readField (const juce::var& target, const juce::String& field)
            {
                if (const auto* items = target.getArray())
                {
                    const bool isIndex = field.isNotEmpty() && field.containsOnly ("0123456789")
                                      && (field == "0" || ! field.startsWithChar ('0'));
                    return isIndex && field.getLargeIntValue() < items->size() ? (*items)[field.getIntValue()] : juce::var();
                }

                // No object holds an empty key (evalObject writes it as "?"), and a JUCE property
                // name cannot be empty: a half-typed o["k"] streams as o[""] and reads null.
                if (field.isNotEmpty() && target.isObject() && asComponent (target) == nullptr && asBinding (target) == nullptr)
                    return target.getDynamicObject()->getProperty (field);

                return {};
            }

            /** Spec 3.3: `.length` of an array, a pluck over an array, else one field. */
            static juce::var member (const juce::var& target, const juce::String& field)
            {
                if (const auto* items = target.getArray())
                {
                    if (field == "length")
                        return (double) items->size();

                    juce::Array<juce::var> plucked;

                    for (const auto& item : *items)
                        plucked.add (readField (item, field));

                    return plucked;
                }

                return readField (target, field);
            }

            static juce::var index (const juce::var& target, const juce::var& key)
            {
                if (const auto* items = target.getArray())
                {
                    if (! isNumber (key))
                        return {};

                    const auto i = (double) key;
                    return juce::exactlyEqual (i, std::floor (i)) && i >= 0 && i < items->size() ? (*items)[(int) i] : juce::var();
                }

                if (isNull (key))
                    return {};

                return member (target.isArray() ? juce::var() : target, toJsString (key));
            }

            juce::var unary (const Node& n)
            {
                const auto operand = eval (*n.children[0], false).value;
                return n.name == "!" ? juce::var (! isTruthy (operand)) : juce::var (-toNumber (operand));
            }

            juce::var binary (const Node& n)
            {
                const auto& op = n.name;
                const auto left = eval (*n.children[0], false).value;

                if (op == "&&")  return isTruthy (left) ? eval (*n.children[1], false).value : left;
                if (op == "||")  return isTruthy (left) ? left : eval (*n.children[1], false).value;

                const auto right = eval (*n.children[1], false).value;

                if (op == "+")
                {
                    if (left.isString() || right.isString())
                        return toJsString (left) + toJsString (right);

                    return toNumber (left) + toNumber (right);
                }

                if (op == "==")  return looselyEquals (left, right);
                if (op == "!=")  return ! looselyEquals (left, right);

                const auto a = toNumber (left), b = toNumber (right);

                if (op == "-")   return a - b;
                if (op == "*")   return a * b;
                if (op == "/")   return juce::exactlyEqual (b, 0.0) ? 0.0 : a / b;   // spec 3.2: divisor 0 gives 0
                if (op == "%")   return juce::exactlyEqual (b, 0.0) ? 0.0 : std::fmod (a, b);
                if (op == ">")   return a > b;
                if (op == "<")   return a < b;
                if (op == ">=")  return a >= b;
                if (op == "<=")  return a <= b;
                return {};
            }

            juce::Array<juce::var> evalArgs (const Node& call)
            {
                juce::Array<juce::var> args;

                for (const auto& child : call.children)
                    args.add (eval (*child, false).value);

                return args;
            }

            Result evalCall (const Node& n, bool valuePosition)
            {
                if (n.name == "Query" || n.name == "Mutation")   // only valid as a whole statement (spec 2.1)
                {
                    if (valuePosition)
                        report ("inline-reserved");

                    return { {}, valuePosition };
                }

                if (n.name == "Action")
                    return {};   // actions are evaluated in Milestone 2

                if (n.atCall)
                {
                    if (isBuiltinFunction (n.name))
                        return { callBuiltin (n.name, evalArgs (n)) };

                    if (isBuiltinAction (n.name) || lib.findAction (n.name) != nullptr)
                        return {};   // actions are evaluated in Milestone 2

                    if (lib.findFunction (n.name) != nullptr)
                    {
                        const auto fn = functions.find (n.name);
                        return { fn != functions.end() ? fn->second (evalArgs (n)) : juce::var() };
                    }

                    report ("unknown-function");
                    return {};
                }

                if (const auto* spec = lib.findComponent (n.name))
                    return buildComponent (*spec, n);

                report ("unknown-component", stack.empty() ? juce::String() : stack.back(), false, n.name);
                return { {}, true };
            }

            /** Spec 8.4: positional args to props in schema order; a required prop that is
                missing or null drops the component unless the schema has a default. */
            Result buildComponent (const CallSpec& spec, const Node& call)
            {
                const auto statementId = stack.empty() ? juce::String() : stack.back();
                juce::DynamicObject::Ptr component (new ComponentValue (spec.name, statementId));

                if (call.children.size() > spec.props.size())
                    report ("excess-args", statementId, false, spec.name);

                for (size_t i = 0; i < spec.props.size(); ++i)
                {
                    const auto& prop = spec.props[i];
                    const bool given = i < call.children.size();
                    juce::var value;

                    if (given)
                    {
                        const auto& arg = *call.children[i];

                        if (prop.bindable && arg.kind == Node::Kind::StateRef)
                            value = new BindingValue (arg.name);
                        else if (auto r = eval (arg, true); ! r.omit)
                            value = r.value;
                    }

                    if (isNull (value) && prop.required)
                    {
                        if (! prop.schema.hasProperty ("default"))
                        {
                            report (given ? "null-required" : "missing-required", statementId, false, spec.name);
                            return { {}, true };
                        }

                        value = prop.schema["default"];
                    }

                    if (! isNull (value))
                        component->setProperty (prop.name, value);
                }

                return { component.get() };
            }

            //==============================================================================
            const ProgramSnapshot& snap;
            const Library& lib;
            const FunctionMap& functions;
            std::map<juce::String, const Statement*> byName;
            std::map<juce::String, Result> memo;
            std::vector<juce::String> stack;
            std::set<juce::String> cycleCuts;   // references that closed a cycle during evaluation
            bool cut = false, limitReported = false;
            int evalDepth = 0;
            long steps = 0;
            juce::DynamicObject::Ptr state;
            Evaluated out;
        };
    }

    Evaluated evaluate (const ProgramSnapshot& snapshot, const Library& library, const FunctionMap& functions)
    {
        try
        {
            return Evaluator (snapshot, library, functions).run();
        }
        catch (...)
        {
            Evaluated failed;
            failed.errors.push_back ({ "parser", "parse-exception", {}, {}, {}, "the evaluator failed", {}, false });
            return failed;
        }
    }
}
