#include "Runtime.h"
#include "Merge.h"

namespace openui::lang
{
    namespace
    {
        /** Resets the drain flag even if a task (a host's onChange) throws; not once the runtime is gone. */
        struct DrainScope
        {
            bool& flag;
            const std::weak_ptr<bool>& token;
            ~DrainScope()  { if (! token.expired()) flag = false; }
        };

        /** prompt.md 7.1: a whole line holding the `kind` marker, with or without attributes. */
        bool isMarkerLine (const juce::String& line, const juce::String& kind)
        {
            const auto prefix = "]]>openui:" + kind;
            const auto next = line.substring (prefix.length(), prefix.length() + 1);
            return line.startsWith (prefix) && (next.isEmpty() || next == "?" || next == "\r");
        }

        /** The reference's `framed` (response.ts): a finished `content` marker line has arrived.
            Its bundleBlocked includes isStreaming, so a framed response blocks clicks until the host
            ends the stream, end line or not (spec 4.7: the host signals the end). Only finished
            lines count. ponytail: a content marker in the middle of a line (7.1's exception) and
            the reference's other isBundle cases (an `end` line or a scripts section with no content
            line) are not looked for. */
        bool isFramedResponse (const juce::String& text)
        {
            for (int start = 0, nl = text.indexOfChar ('\n'); nl >= 0; start = nl + 1, nl = text.indexOfChar (start, '\n'))
                if (isMarkerLine (text.substring (start, nl), "content"))
                    return true;

            return false;
        }

        /** Spec 5.2: the `$variable` bound to a prop of the component whose `name` is `field`.
            ponytail: matched anywhere in the tree, not per form; scope it by form when two forms
            bind same-named fields. */
        juce::String boundStateOf (const juce::var& v, const juce::String& field)
        {
            if (const auto* list = v.getArray())
            {
                for (const auto& item : *list)
                    if (auto found = boundStateOf (item, field); found.isNotEmpty())
                        return found;

                return {};
            }

            auto* obj = v.getDynamicObject();

            if (obj == nullptr)
                return {};

            const bool named = asComponent (v) != nullptr && obj->getProperty ("name") == juce::var (field);

            for (const auto& p : obj->getProperties())
            {
                if (const auto* binding = asBinding (p.value); binding != nullptr && named)
                    return binding->target;

                if (auto found = boundStateOf (p.value, field); found.isNotEmpty())
                    return found;
            }

            return {};
        }
    }

    Runtime::Runtime (Library l, FunctionMap f, ToolProvider& t)
        : library (std::move (l)), functions (std::move (f)), tools (t) {}

    Runtime::~Runtime()
    {
        alive.reset();
    }

    void Runtime::post (std::function<void()> task)
    {
        work.push_back (std::move (task));

        if (draining)
            return;   // the loop below, further up the stack, runs it next

        draining = true;
        const std::weak_ptr<bool> token = alive;
        const DrainScope scope { draining, token };

        while (! work.empty())
        {
            auto next = std::move (work.front());
            work.pop_front();
            next();

            if (token.expired())
                return;   // a callback destroyed the runtime: touch nothing more (Runtime.h)
        }
    }

    void Runtime::push (const juce::String& chunk)
    {
        // A chunk after end() starts a new stream in the parser; query keys and results carry over,
        // so a query whose args the new program leaves alone is not called again.
        post ([this, chunk]
        {
            if (patching)   // a response during a patch: the patch ends first, as endPatch() (Runtime.h)
            {
                const std::weak_ptr<bool> token = alive;
                finishPatch();

                if (token.expired())
                    return;
            }

            if (std::exchange (ended, false))
                streamText.clear();

            streamText += chunk;
            program = streamText;
            parser.push (chunk);
            refresh();
        });
    }

    void Runtime::end()
    {
        post ([this] { endStream(); });
    }

    void Runtime::endStream()
    {
        parser.end();
        ended = true;
        refresh();
    }

    void Runtime::beginPatch()
    {
        post ([this]
        {
            if (! patching && ! ended)   // the open stream ends first, as end() would (Runtime.h)
            {
                const std::weak_ptr<bool> token = alive;
                endStream();

                if (token.expired())
                    return;
            }

            if (! std::exchange (patching, true))
                patchBase = program;   // a second beginPatch restarts the patch over the same program

            streamText.clear();
            showProgram (mergeProvisional (patchBase, streamText), false);
        });
    }

    void Runtime::pushPatch (const juce::String& chunk)
    {
        post ([this, chunk]
        {
            if (! patching)
                return;

            streamText += chunk;
            showProgram (mergeProvisional (patchBase, streamText), false);
        });
    }

    void Runtime::endPatch()
    {
        post ([this] { finishPatch(); });
    }

    void Runtime::finishPatch()
    {
        if (std::exchange (patching, false))
            showProgram (mergeProgram (patchBase, streamText), true);
    }

    /** Parses `text` from scratch: with no end while a patch streams (spec 4), ended for the merge.
        ponytail: the whole program is parsed again per chunk; parse only the changed spans if long
        programs make patches slow. */
    void Runtime::showProgram (const juce::String& text, bool finished)
    {
        program = text;
        parser.reset();
        parser.push (text);

        if (finished)
            parser.end();

        ended = finished;

        if (finished)
            pruneDeletedRequests();

        refresh();
    }

    void Runtime::applyPatch (const juce::String& text)
    {
        // One task: its three steps queue behind it, so a callback that destroys the runtime stops them.
        post ([this, text] { beginPatch(); pushPatch (text); endPatch(); });
    }

    void Runtime::applyPersisted (const juce::var& saved)
    {
        post ([this, saved] { state.applyPersisted (saved); refresh(); });
    }

    void Runtime::setState (const juce::String& name, const juce::var& value)
    {
        if (name.isEmpty())
            return;   // juce::Identifier asserts on an empty name

        post ([this, name, value]
        {
            if (state.set (name, value))
            {
                if (notifyWrite (name, value, WriteSource::control))
                    refresh();   // an unchanged value evaluates nothing, so an onChange writing it back ends
            }
        });
    }

    void Runtime::setHostOwned (const juce::StringArray& names)
    {
        post ([this, names] { state.setHostOwned (std::set<juce::String> (names.begin(), names.end())); });
    }

    void Runtime::setHostState (const juce::String& name, const juce::var& value)
    {
        if (name.isEmpty())
            return;   // juce::Identifier asserts on an empty name

        post ([this, name, value]
        {
            if (state.set (name, value) && notifyWrite (name, value, WriteSource::host))
                refresh();
        });
    }

    void Runtime::setHostStates (std::vector<std::pair<juce::String, juce::var>> values)
    {
        post ([this, batch = std::move (values)]
        {
            auto changed = false;

            for (const auto& [name, value] : batch)
                if (name.isNotEmpty() && state.set (name, value))   // juce::Identifier asserts on an empty name
                {
                    if (! notifyWrite (name, value, WriteSource::host))
                        return;   // destroyed by the callback

                    changed = true;
                }

            if (changed)
                refresh();
        });
    }

    void Runtime::reportHostDiagnostic (const Diagnostic& d)
    {
        post ([this, d] { actionFailures.push_back (d); });
    }

    bool Runtime::notifyWrite (const juce::String& name, const juce::var& value, WriteSource source)
    {
        if (! onStateWrite)
            return true;

        const std::weak_ptr<bool> token = alive;
        onStateWrite (name, value, source);
        return ! token.expired();   // the callback may destroy the runtime
    }

    void Runtime::setFieldValue (const juce::String& form, const juce::String& field,
                                 const juce::String& componentType, const juce::var& value)
    {
        if (field.isEmpty())
            return;   // juce::Identifier asserts on an empty name

        post ([this, form, componentType, field, value]
        {
            // As the reference's interaction runner: a bound value writes its state, else the field.
            const auto target = boundStateOf (evaluated.root, field);

            if (target.isNotEmpty())
                state.bindField (form, field, componentType, target);

            if (target.isNotEmpty() ? state.set (target, value) : state.setField (form, field, componentType, value))
            {
                if (target.isEmpty() || notifyWrite (target, value, WriteSource::control))
                    refresh();   // unchanged: nothing to evaluate (see setState)
            }
        });
    }

    void Runtime::setPlainField (const juce::String& form, const juce::String& field, const juce::String& componentType,
                                 const juce::var& value)
    {
        if (field.isEmpty())
            return;   // juce::Identifier asserts on an empty name

        post ([this, form, field, componentType, value]
        {
            if (state.setField (form, field, componentType, value))
                refresh();
        });
    }

    void Runtime::bindField (const juce::String& form, const juce::String& field, const juce::String& componentType,
                             const juce::String& var, const juce::var& value)
    {
        if (field.isEmpty())
            return;   // juce::Identifier asserts on an empty name

        post ([this, form, field, componentType, var, value]
        {
            if (var.isNotEmpty())
                state.bindField (form, field, componentType, var);
            else
                state.setField (form, field, componentType, value);   // no refresh: formState is read at event time
        });
    }

    void Runtime::carryField (const juce::String& form, const juce::String& field, const juce::String& componentType,
                              const juce::String& var, const juce::var& value)
    {
        if (field.isEmpty() || var.isEmpty())
            return;

        carries.push_back ({ form, field, componentType, var, value });
        bindField (form, field, componentType, var, {});
    }

    void Runtime::settleCarries()
    {
        if (carries.empty())
            return;

        auto taken = std::move (carries);
        carries.clear();

        post ([this, pending = std::move (taken)]
        {
            bool changed = false;

            for (const auto& c : pending)
            {
                if (! state.isTouched (c.var) && ! c.value.isVoid() && state.set (c.var, c.value))
                {
                    changed = true;

                    if (! notifyWrite (c.var, c.value, WriteSource::control))
                        return;
                }
            }

            if (changed)
                refresh();
        });
    }

    void Runtime::trigger (const juce::String& label, const juce::String& formName, const juce::var& action)
    {
        post ([this, label, formName, action]
        {
            if (! ended && isFramedResponse (streamText))
                return;   // the reference's bundleBlocked: a fenced response waits for the host's end()

            actionFailures.clear();

            if (asAction (action) != nullptr)
                runSteps (action, 0, formName);
            else
                sendEvent ({ "continue_conversation", label, formName, juce::var (new juce::DynamicObject()), {} });
        });
    }

    /** Design 6.7: steps in order. A mutation pauses the plan; its answer continues it. */
    void Runtime::runSteps (const juce::var& action, size_t from, const juce::String& formName)
    {
        const auto& steps = asAction (action)->steps;   // `action` holds them, whatever happens to this
        const std::weak_ptr<bool> token = alive;

        for (auto i = from; i < steps.size() && ! token.expired(); ++i)   // onEvent or onChange may destroy it
        {
            const auto& step = steps[i];

            if (step.inert)
                continue;

            if (step.action == "Set" || step.action == "Reset")
            {
                if (! writeState (step))
                    return;
            }
            else if (step.action == "Run")
            {
                // A copy: a refresh replaces `evaluated`, and the request with it.
                const auto* r = step.targets.isEmpty() ? nullptr : findRequest (step.targets[0]);
                const auto target = r != nullptr ? r->statement : juce::String();

                if (r != nullptr && r->mutation)
                {
                    runMutation (target, [this, action, i, formName] { runSteps (action, i + 1, formName); });
                    return;
                }

                if (r != nullptr)
                    refetchQuery (target);   // spec 6.3: not waited for, never stops the plan
            }
            else
            {
                sendStepEvent (step, formName);
            }
        }
    }

    /** `@Set` (its value evaluated now) and `@Reset` (the declared defaults). False when the value
        failed to evaluate: as a throw in the reference, the action stops. */
    bool Runtime::writeState (const ActionStep& step)
    {
        if (step.action == "Reset")
        {
            for (const auto& target : step.targets)
            {
                if (state.isHostOwned (target))
                {
                    if (! notifyWrite (target, {}, WriteSource::reset))   // the host decides; the store is its own
                        return true;

                    continue;
                }

                const auto declared = evaluated.state.getProperty (juce::Identifier (target), {});

                if (state.reset (target, declared) && ! notifyWrite (target, declared, WriteSource::reset))
                    return true;
            }
        }
        else if (step.value != nullptr && step.targets.size() == 1)
        {
            std::vector<Diagnostic> errors;
            const auto value = evaluateExpression (*step.value, parser.snapshot(), library, functions, live, &errors);

            if (keepRuntimeErrors (errors))
                return false;

            if (state.set (step.targets[0], value) && ! notifyWrite (step.targets[0], value, WriteSource::action))
                return true;
        }
        else
        {
            return true;   // a Set with no value or target writes nothing (the reference skips it)
        }

        refresh();
        return true;
    }

    void Runtime::sendStepEvent (const ActionStep& step, const juce::String& formName)
    {
        auto* params = new juce::DynamicObject();
        HostEvent event { step.action, {}, formName, juce::var (params), {} };

        if (step.action == "ToAssistant")
        {
            event.type = "continue_conversation";
            event.humanFriendlyMessage = step.args.isEmpty() ? juce::String() : step.args[0].toString();

            if (step.args.size() > 1)
                params->setProperty ("context", step.args[1]);
        }
        else if (step.action == "OpenUrl")
        {
            event.type = "open_url";
            params->setProperty ("url", step.args.isEmpty() ? juce::var() : step.args[0]);
        }
        else if (const auto* spec = library.findAction (step.action))
        {
            for (size_t i = 0; i < spec->props.size() && (int) i < step.args.size(); ++i)
                params->setProperty (juce::Identifier (spec->props[i].name), step.args[(int) i]);
        }
        else
        {
            return;   // not an action of this library: nothing to send
        }

        sendEvent (std::move (event));
    }

    /** Spec 6.3: the form state as of now, so an earlier step's write is visible. */
    void Runtime::sendEvent (HostEvent event)
    {
        event.formState = state.formState (event.formName);

        if (onEvent)
            onEvent (event);
    }

    bool Runtime::keepRuntimeErrors (const std::vector<Diagnostic>& errors)
    {
        bool failed = false;

        for (auto d : errors)
        {
            if (d.code != "runtime-error")
                continue;   // a parse-time error the program's own evaluation already reports

            d.source = "runtime";
            actionFailures.push_back (std::move (d));
            failed = true;
        }

        return failed;
    }

    /** Evaluates with the live state, applies new defaults, runs queries once the stream ended
        (spec 4 rule 6), then tells the listener. */
    void Runtime::refresh()
    {
        const auto snapshot = parser.snapshot();
        live.state = state.values();
        evaluated = evaluate (snapshot, library, functions, live);
        // Only an ended program names a mutation's tool: a streaming one may hold half of it ("de").
        const bool mutationsReset = ended && resetChangedMutations();
        state.applyDefaults (evaluated.state);

        if (const auto after = state.values(); mutationsReset || compactJson (after) != compactJson (live.state))
        {
            live.state = after;   // a new default, or a mutation back to idle, changed what the evaluation read
            evaluated = evaluate (snapshot, library, functions, live);
        }

        readQueryOptions (snapshot);

        if (ended)
            runQueries();

        if (onChange)
            onChange();
    }
}
