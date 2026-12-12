#include "Evaluator.h"
#include "ArgCheck.h"
#include "Builtins.h"
#include "Operators.h"
#include "Reach.h"
#include "Values.h"

#include <algorithm>
#include <set>

namespace openui::lang
{
    namespace
    {
        using detail::Result;

        constexpr size_t maxReferenceDepth = 256;     // ponytail: bounds a ref chain; deeper reads as null
        constexpr int maxEvaluationDepth = 512;        // nested evaluation frames before a runtime-error (stack safety)
        constexpr long maxEvaluationSteps = 1000000;   // bounds re-evaluation of uncached cyclic statements

        class Evaluator final : public detail::ArgChecker
        {
        public:
            Evaluator (const ProgramSnapshot& s, const Library& l, const FunctionMap& f, const LiveInputs& in)
                : ArgChecker (l, s.ended), snap (s), functions (f), live (&in)
            {
                for (const auto* statement : snap.statements)
                    byName[statement->name] = statement;
            }

            Evaluated run()
            {
                prepare();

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
                collectRequests();
                return std::move (out);
            }

            /** One stored expression against the program and live inputs (design 6.7), and its errors. */
            juce::var value (const Node& expression, std::vector<Diagnostic>* errors)
            {
                prepare();
                out.errors.clear();   // the defaults' errors belong to the program, not this expression
                const auto result = eval (expression, false).value;

                if (errors != nullptr)
                    *errors = std::move (out.errors);

                return result;
            }

        private:
            void prepare()
            {
                out.incomplete = snap.incomplete;
                const auto* given = std::exchange (live, &noLiveInputs);   // defaults never read live values
                out.state = stateDefaults();
                live = given;
                memo.clear();   // defaults saw later $variables as null, and no live input; rendering must not reuse those results
            }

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

            /** Spec 2.3: unresolved names, by walking references from the entry and from state,
                query and mutation statements (both ternary branches count); orphans from
                reachableFrom, the walk the editing merge uses too. */
            void collectReferences (const Statement* entry)
            {
                std::set<juce::String> done, unresolved;
                std::vector<juce::String> path;

                std::function<void (const Statement&)> visit = [&] (const Statement& s)
                {
                    if (path.size() > maxReferenceDepth)
                        return;

                    path.push_back (s.name);

                    walkReferences (*s.value, [&] (const Node& n)
                    {
                        const auto it = byName.find (n.name);

                        if (it != byName.end() && (it->second->kind == Statement::Kind::Query || it->second->kind == Statement::Kind::Mutation))
                            return;   // materialize.ts: a request read is a runtime ref, not walked (each is a root below)

                        if (it == byName.end() || std::find (path.begin(), path.end(), n.name) != path.end())
                            unresolved.insert (n.name);
                        else if (done.count (n.name) == 0)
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

                if (entry == nullptr)
                    return;

                const auto reached = reachableFrom (snap, entry->name);

                for (const auto* s : snap.statements)
                    if (s != entry && s->kind == Statement::Kind::Value && reached.count (s->name) == 0)
                        out.orphans.add (s->name);
            }

            //==============================================================================
            void report (const juce::String& code, const juce::String& statementId, bool warning = false,
                         const juce::String& component = {}, const juce::String& path = {})
            {
                Diagnostic d;
                d.source = "parser";
                d.code = code;
                d.statementId = statementId;
                d.component = component;
                d.path = path;
                d.warning = warning;
                out.errors.push_back (detail::describeDiagnostic (std::move (d), lib));
            }

            void report (const juce::String& code)  { report (code, statementId()); }

            void reportLimit (const juce::String& message)
            {
                report ("runtime-error");
                out.errors.back().source = "runtime";
                out.errors.back().message = message;
            }

            juce::String statementId() const override  { return stack.empty() ? reportingAs : stack.back(); }
            void addError (Diagnostic d) override  { out.errors.push_back (detail::describeDiagnostic (std::move (d), lib)); }

            Result evalStatement (const Statement& s, bool valuePosition)
            {
                if (s.kind == Statement::Kind::Mutation)
                {
                    const auto it = live->mutations.find (s.name);
                    return { it != live->mutations.end() ? it->second : mutationResult ("idle") };
                }

                if (s.kind == Statement::Kind::Query)   // spec 6.1: the latest result, or the defaults before the first
                {
                    if (const auto it = live->queryResults.find (s.name); it != live->queryResults.end())
                        return { it->second };

                    return { s.value->children.size() > 2 ? eval (*s.value->children[2], false).value : juce::var() };
                }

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
                    else if (depthReported.insert (statementId()).second)
                        reportLimit ("reference chain too deep");

                    return { {}, true };
                }

                if (const auto cached = memo.find (name); cached != memo.end())
                    return cached->second;

                // Spec 2.3: a statement referenced from two places is evaluated separately at each.
                // A result is cached only when no cycle cut or limit shaped it.
                const bool outer = std::exchange (cut, false);
                const auto outerLoop = std::exchange (loopVars, {});   // a statement never sees loop variables
                stack.push_back (name);
                auto result = evalStatement (*it->second, valuePosition);
                stack.pop_back();
                loopVars = outerLoop;
                const bool inner = cut;
                cut = outer || inner;

                if (! inner)
                    memo[name] = result;

                return result;
            }

            /** Every evaluation goes through here: bounds nesting (stack safety) and total work. */
            Result eval (const Node& n, bool valuePosition) override
            {
                if (evalDepth >= maxEvaluationDepth || ++steps > maxEvaluationSteps)
                {
                    cut = true;

                    if (! limitReported)
                    {
                        limitReported = true;
                        reportLimit ("evaluation too deep or too long");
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
                    case Node::Kind::Ref:
                        if (const auto* element = loopVariable (n.name))
                            return { *element };

                        return evalRef (n.name, valuePosition);
                    case Node::Kind::StateRef:  return { readState (n.name) };
                    case Node::Kind::Assign:    return { new BindingValue (n.name) };
                    case Node::Kind::Call:      return evalCall (n, valuePosition);
                    case Node::Kind::Member:    return { readMember (eval (*n.children[0], false).value, n.name) };
                    case Node::Kind::Index:     return { readIndex (eval (*n.children[0], false).value, eval (*n.children[1], false).value) };
                    case Node::Kind::Unary:     return { unary (n) };
                    case Node::Kind::Binary:    return { binary (n) };
                    case Node::Kind::Ternary:
                        return eval (*n.children[isTruthy (eval (*n.children[0], false).value) ? 1 : 2], false);
                }

                return {};
            }

            juce::var readState (const juce::String& name) const
            {
                if (const auto* current = live->state.getDynamicObject(); current != nullptr && current->hasProperty (name))
                    return current->getProperty (name);

                return state->getProperty (name);
            }

            /** Spec 6.1 and 6.2: every Query and Mutation with its tool and args evaluated against the
                live inputs, for the runtime to call; queries that read each other are `query-cycle`. */
            void collectRequests()
            {
                const auto reads = queriesRead (snap);
                const auto cycles = queriesInCycles (reads);

                for (const auto* s : snap.statements)
                {
                    if (s->kind != Statement::Kind::Query && s->kind != Statement::Kind::Mutation)
                        continue;

                    ToolRequest request;
                    request.statement = s->name;
                    request.mutation = s->kind == Statement::Kind::Mutation;
                    request.inCycle = cycles.count (s->name) != 0;
                    request.readsQueries = reads.at (s->name);

                    // Reported under the request's name, but not put on the stack: a query reading its own
                    // result reads that result, not a cut cycle. A statement the args read reports as itself.
                    reportingAs = s->name;
                    const auto& args = s->value->children;
                    request.tool = args.empty() ? juce::String() : toJsString (eval (*args[0], false).value);
                    request.args = args.size() > 1 ? eval (*args[1], false).value : juce::var();
                    reportingAs = {};

                    if (request.inCycle)
                        report ("query-cycle", s->name);

                    out.requests.push_back (std::move (request));
                }
            }

            /** The innermost @Each binding of `name`, or null (spec 3.5: it shadows a statement). */
            const juce::var* loopVariable (const juce::String& name) const
            {
                for (auto it = loopVars.rbegin(); it != loopVars.rend(); ++it)
                    if (it->first == name)
                        return &it->second;

                return nullptr;
            }

            std::map<juce::String, juce::var> visibleLoopVariables() const
            {
                std::map<juce::String, juce::var> bound;

                for (const auto& [name, element] : loopVars)
                    bound[name] = element;   // an inner binding overwrites an outer one

                return bound;
            }

            /** Spec 3.5: the template once per element, with the loop variable bound; [] for a
                non-array. Not cached: statements it reads are, and they never see the binding. */
            juce::var evalEach (const Node& call)
            {
                juce::Array<juce::var> results;
                const auto items = call.children.empty() ? juce::var() : eval (*call.children[0], false).value;
                const auto* list = items.getArray();

                if (list == nullptr || call.children.size() < 3)
                    return results;

                const auto name = toJsString (eval (*call.children[1], false).value);

                for (const auto& element : *list)
                {
                    loopVars.emplace_back (name, element);
                    auto r = eval (*call.children[2], true);
                    loopVars.pop_back();

                    if (! r.omit)
                        results.add (r.value);
                }

                return results;
            }

            juce::var evalArray (const Node& n)
            {
                juce::Array<juce::var> items;

                for (size_t i = 0; i < n.children.size(); ++i)
                    if (auto r = eval (*n.children[i], true); ! r.omit)
                        items.add (tagSourceIndex (r.value, i));

                return items;
            }

            juce::var evalObject (const Node& n)
            {
                auto* o = new juce::DynamicObject();

                for (size_t i = 0; i < n.children.size(); ++i)
                    o->setProperty (n.keys[(int) i].isEmpty() ? juce::String ("?") : n.keys[(int) i], eval (*n.children[i], false).value);

                return o;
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

                return applyBinary (op, left, eval (*n.children[1], false).value);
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
                    return { joinActions (n) };

                if (n.atCall)
                {
                    if (n.name == "Each")
                        return { evalEach (n) };

                    if (isBuiltinFunction (n.name))
                        return { callBuiltin (n.name, evalArgs (n)) };

                    if (isActionCall (n))
                        return { actionCall (n) };

                    if (const auto* spec = lib.findFunction (n.name))
                    {
                        const auto fn = functions.find (n.name);
                        return { callFunction (*spec, n, fn != functions.end() ? &fn->second : nullptr) };
                    }

                    report ("unknown-function", statementId(), false, n.name);
                    return {};
                }

                if (const auto* spec = lib.findComponent (n.name))
                    return buildComponent (*spec, n);

                report ("unknown-component", statementId(), false, n.name);
                return { {}, true };
            }

            /** Spec 6.3: `Action([...])` joins its items' steps in order; items that are not actions are dropped. */
            juce::var joinActions (const Node& call)
            {
                auto* joined = new ActionValue();
                const juce::var result (joined);

                if (call.children.empty())
                    return result;

                const auto items = eval (*call.children[0], false).value;
                const auto add = [joined] (const juce::var& item)
                {
                    if (const auto* action = asAction (item))
                        joined->steps.insert (joined->steps.end(), action->steps.begin(), action->steps.end());
                };

                if (const auto* list = items.getArray())
                    for (const auto& item : *list)
                        add (item);
                else
                    add (items);

                return result;
            }

            /** Spec 6.3 and the fixtures README: every action call is an Action of one step. `@Set`,
                `@Reset` and `@Run` name their targets instead of evaluating them; a Set keeps a copy
                of its value expression, which runs when the action runs, with the @Each elements in
                scope put in as literals (spec 3.5). */
            juce::var actionCall (const Node& call)
            {
                ActionStep step;
                step.action = call.name;
                const auto& args = call.children;

                if (call.name == "Reset")
                {
                    for (const auto& arg : args)
                        if (arg->kind == Node::Kind::StateRef)
                            step.targets.add (arg->name);

                    for (const auto& target : step.targets)
                        step.args.add (target);
                }
                else if (call.name == "Set" || call.name == "Run")
                {
                    const auto wanted = call.name == "Run" ? Node::Kind::Ref : Node::Kind::StateRef;
                    const bool named = ! args.empty() && args[0]->kind == wanted;

                    if (named)
                        step.targets.add (args[0]->name);

                    step.args.add (named ? juce::var (args[0]->name) : juce::var());

                    if (call.name == "Set")
                    {
                        if (args.size() > 1)
                            step.value = args[1]->cloneWith (visibleLoopVariables());

                        step.args.add (args.size() > 1 ? eval (*args[1], false).value : juce::var());
                    }
                }
                else if (const auto* spec = lib.findAction (call.name); spec != nullptr && ! isBuiltinAction (call.name))
                {
                    auto checked = checkArgs (*spec, call, true);   // a library action's params in order (spec 6.3)
                    step.args = std::move (checked.values);
                    step.inert = ! checked.valid;
                }
                else
                {
                    // ToAssistant(message, context?) and OpenUrl(url); extra arguments are dropped.
                    const size_t cap = call.name == "ToAssistant" ? 2 : 1;

                    for (size_t i = 0; i < std::min (cap, args.size()); ++i)
                        step.args.add (eval (*args[i], false).value);
                }

                auto* action = new ActionValue();
                action->steps.push_back (std::move (step));
                return action;
            }

            /** Design 6.2: only values fixed when the program is parsed are type-checked. True when the
                expression reads state or a binding, calls a function, or reads a query or mutation,
                directly or through a statement. An action call is an action whatever its arguments read. */
            bool dependsOnRuntime (const Node& n) override
            {
                if (const auto known = runtimeMemo.find (&n); known != runtimeMemo.end())
                    return known->second;

                if (runtimeDepth >= maxEvaluationDepth)
                    return true;   // too deep to tell: unchecked is the safe answer

                ++runtimeDepth;
                runtimeMemo[&n] = false;   // ponytail: a reference cycle reads as fixed (cycles render unresolved anyway)
                const bool runtime = readsRuntime (n);
                runtimeMemo[&n] = runtime;
                --runtimeDepth;
                return runtime;
            }

            bool readsRuntime (const Node& n)
            {
                if (n.kind == Node::Kind::StateRef || n.kind == Node::Kind::Assign)
                    return true;

                if (isActionCall (n))
                    return false;

                if (n.kind == Node::Kind::Call && n.atCall)
                    return true;

                if (n.kind == Node::Kind::Ref)
                {
                    if (loopVariable (n.name) != nullptr)
                        return true;   // an @Each element: known when the call runs

                    const auto it = byName.find (n.name);

                    if (it == byName.end())
                        return false;

                    const auto outerLoop = std::exchange (loopVars, {});   // a statement never sees loop variables
                    const bool runtime = it->second->kind != Statement::Kind::Value || dependsOnRuntime (*it->second->value);
                    loopVars = outerLoop;
                    return runtime;
                }

                for (const auto& child : n.children)
                    if (dependsOnRuntime (*child))
                        return true;

                return false;
            }

            //==============================================================================
            const ProgramSnapshot& snap;
            const FunctionMap& functions;
            const LiveInputs noLiveInputs;
            const LiveInputs* live;   // noLiveInputs while computing the declared defaults
            std::map<juce::String, const Statement*> byName;
            std::map<juce::String, Result> memo;
            std::vector<juce::String> stack;
            std::vector<std::pair<juce::String, juce::var>> loopVars;   // @Each bindings in scope, innermost last
            std::set<juce::String> depthReported;   // statements that hit the reference-depth cap (reported once each)
            std::set<juce::String> cycleCuts;   // references that closed a cycle during evaluation
            std::map<const Node*, bool> runtimeMemo;   // dependsOnRuntime, per node
            juce::String reportingAs;   // statementId() while the stack is empty (a request's tool and args)
            bool cut = false, limitReported = false;
            int evalDepth = 0, runtimeDepth = 0;
            long steps = 0;
            juce::DynamicObject::Ptr state;
            Evaluated out;
        };
    }

    Evaluated evaluate (const ProgramSnapshot& snapshot, const Library& library, const FunctionMap& functions)
    {
        return evaluate (snapshot, library, functions, LiveInputs{});
    }

    Evaluated evaluate (const ProgramSnapshot& snapshot, const Library& library, const FunctionMap& functions, const LiveInputs& live)
    {
        try
        {
            return Evaluator (snapshot, library, functions, live).run();
        }
        catch (...)
        {
            Evaluated failed;
            failed.errors.push_back ({ "parser", "parse-exception", {}, {}, {}, "the evaluator failed", {}, false, {} });
            return failed;
        }
    }

    juce::var evaluateExpression (const Node& expression, const ProgramSnapshot& snapshot, const Library& library,
                                  const FunctionMap& functions, const LiveInputs& live, std::vector<Diagnostic>* errors)
    {
        try
        {
            return Evaluator (snapshot, library, functions, live).value (expression, errors);
        }
        catch (...)
        {
            if (errors != nullptr)
                errors->push_back ({ "runtime", "runtime-error", {}, {}, {}, "the evaluator failed", {}, false, {} });

            return {};
        }
    }
}
