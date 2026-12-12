#include "Runtime.h"

#include <algorithm>
#include <cmath>

// Spec 6.1 and 6.2: the runtime's tool calls (query scheduling, answers, refresh intervals,
// mutation runs, fetch state).
namespace openui::lang
{
    namespace
    {
        /** `source` is "query" or "mutation" (spec 8.3; component "Query" or "Mutation"). */
        Diagnostic toolFailure (const juce::String& source, const juce::String& statement, const juce::String& tool,
                                const juce::String& code, const juce::String& message, const juce::String& hint = {})
        {
            Diagnostic d;
            d.source = source;
            d.code = code;
            d.statementId = statement;
            d.component = source == "query" ? "Query" : "Mutation";
            d.message = message;
            d.hint = hint;
            d.toolName = tool;
            return d;
        }

        /** Spec 8.3, as the reference's OpenUIError; an empty field is left out. */
        juce::var queryErrorObject (const Diagnostic& d)
        {
            auto* o = new juce::DynamicObject();

            for (const auto& [key, value] : { std::pair<const char*, const juce::String&> { "source", d.source },
                                              { "code", d.code }, { "statementId", d.statementId },
                                              { "component", d.component }, { "toolName", d.toolName },
                                              { "message", d.message }, { "hint", d.hint } })
                if (value.isNotEmpty())
                    o->setProperty (key, value);

            return o;
        }

        /** The interval comes from model output (`Query (..., 1e-12)`): shorter than this, every
            host tick would be a beat and the tool would be called as fast as the host's timer. */
        constexpr double minRefreshSeconds = 0.05;

        /** A refresh interval in seconds, at least minRefreshSeconds; anything but a finite positive
            number is none. */
        double refreshSecondsOf (const juce::var& v)
        {
            const double seconds = (v.isInt() || v.isInt64() || v.isDouble()) ? (double) v : 0.0;
            return std::isfinite (seconds) && seconds > 0.0 ? std::max (seconds, minRefreshSeconds) : 0.0;
        }

        /** A provider's `done` counts once: a second call would finish the call, and run the rest of
            a mutation's plan, again. */
        std::function<void (ToolResult)> answerOnce (std::function<void (ToolResult)> callback)
        {
            return [done = std::move (callback), answered = std::make_shared<bool> (false)] (ToolResult result)
            {
                if (! std::exchange (*answered, true))
                    done (std::move (result));
            };
        }
    }

    void Runtime::tick (double nowSeconds)
    {
        post ([this, nowSeconds] { tickQueries (nowSeconds); });
    }

    void Runtime::refetch (const juce::String& statement)
    {
        post ([this, statement] { refetchQuery (statement); });
    }

    void Runtime::refetchQuery (const juce::String& statement)
    {
        const auto* r = findRequest (statement);
        const auto it = queries.find (statement);

        if (r == nullptr || r->mutation || r->inCycle || it == queries.end() || it->second.waiting)
            return;

        if (! ended || it->second.inFlight)   // held: runQueries() fetches it once the stream has ended
        {
            it->second.needsRefetch = true;
            return;
        }

        startQuery (*r);
        refresh();
    }

    /** Spec 6.2 and the reference's fireMutation: `onSuccess` runs only on success. Not while
        streaming (spec 4), not while already loading, not when its args fail to evaluate: then the
        plan simply stops, as the reference's `false`. */
    void Runtime::runMutation (const juce::String& statement, std::function<void()> onSuccess)
    {
        const auto* r = findRequest (statement);
        const auto status = live.mutations.count (statement) != 0 ? live.mutations[statement]["status"] : juce::var();

        if (! ended || r == nullptr || status == juce::var ("loading"))
            return;

        const auto tool = r->tool;
        const auto snapshot = parser.snapshot();
        juce::var args (new juce::DynamicObject());

        for (const auto* s : snapshot.statements)
        {
            if (s->name != statement || s->kind != Statement::Kind::Mutation || s->value->children.size() < 2)
                continue;

            std::vector<Diagnostic> errors;   // spec 6.2: evaluated now, with the current state
            const auto evaluatedArgs = evaluateExpression (*s->value->children[1], snapshot, library, functions, live, &errors);

            if (keepRuntimeErrors (errors))
                return;

            if (! evaluatedArgs.isVoid())
                args = evaluatedArgs;
        }

        if (const auto available = tools.toolNames(); ! available.contains (tool))   // case-sensitive (spec 6.4)
        {
            failures[statement] = toolFailure ("mutation", statement, tool, "tool-not-found", "Mutation tool \"" + tool + "\" not found",
                                               available.isEmpty() ? juce::String() : "Available tools: " + available.joinIntoString (", "));
            live.mutations[statement] = mutationResult ("error", {}, failures[statement].message);
            refresh();
            return;
        }

        const std::weak_ptr<bool> token = alive;
        const int generation = mutationCalls[statement] = ++nextCall;
        live.mutations[statement] = mutationResult ("loading");
        refresh();

        if (token.expired())
            return;   // onChange destroyed the runtime

        try
        {
            tools.call (tool, args, answerOnce ([this, token, statement, tool, generation, onSuccess] (ToolResult result)
            {
                if (! token.expired())
                    post ([this, statement, tool, generation, onSuccess, result] { finishMutation (statement, tool, generation, result, onSuccess); });
            }));
        }
        catch (...)
        {
            finishMutation (statement, tool, generation, { false, {}, "tool-error", "the tool provider threw" }, onSuccess);
        }
    }

    void Runtime::finishMutation (const juce::String& statement, const juce::String& tool, int generation, const ToolResult& result,
                                  const std::function<void()>& onSuccess)
    {
        if (const auto call = mutationCalls.find (statement); call == mutationCalls.end() || call->second != generation)
            return;   // stale: the statement was deleted (and maybe re-added) since this call

        if (const auto it = mutationTools.find (statement); it != mutationTools.end() && it->second != tool)
            return;   // stale: a follow-up changed the tool since this call, and reset the mutation

        if (result.ok)
        {
            live.mutations[statement] = mutationResult ("success", result.data);
            failures.erase (statement);
        }
        else
        {
            const bool mcp = result.code == "mcp-error";
            failures[statement] = toolFailure ("mutation", statement, tool, mcp ? "mcp-error" : "tool-error",
                                               mcp ? "Mutation \"" + tool + "\" returned an error: " + result.message
                                                   : "Mutation \"" + tool + "\" failed: " + result.message);
            live.mutations[statement] = mutationResult ("error", {}, result.message);
        }

        const std::weak_ptr<bool> token = alive;
        refresh();

        if (result.ok && onSuccess && ! token.expired())   // onChange may destroy the runtime
            onSuccess();
    }

    /** The reference's registerMutations: a mutation whose tool changed (a follow-up response) goes
        back to idle, its failure cleared. True when one did. ponytail: a removed mutation keeps its
        state until a statement of that name runs again; drop it here if that ever shows. */
    bool Runtime::resetChangedMutations()
    {
        bool reset = false;

        for (const auto& r : evaluated.requests)
        {
            if (! r.mutation)
                continue;

            auto [it, added] = mutationTools.try_emplace (r.statement, r.tool);

            if (added || it->second == r.tool)
                continue;

            it->second = r.tool;
            failures.erase (r.statement);
            reset = live.mutations.erase (r.statement) > 0 || reset;   // a failure always has a status too
        }

        return reset;
    }

    /** A patch that deleted a query or mutation takes its cache with it: a statement of that name
        added later starts clean, and an answer still in flight for it is dropped (finishQuery). */
    void Runtime::pruneDeletedRequests()
    {
        std::map<juce::String, Statement::Kind> declared;

        for (const auto* s : parser.snapshot().statements)
            declared[s->name] = s->kind;

        const auto kept = [&] (const juce::String& name, Statement::Kind kind)
        {
            const auto it = declared.find (name);
            return it != declared.end() && it->second == kind;
        };

        for (auto it = queries.begin(); it != queries.end();)
        {
            if (kept (it->first, Statement::Kind::Query))
            {
                ++it;
                continue;
            }

            live.queryResults.erase (it->first);
            failures.erase (it->first);
            it = queries.erase (it);
        }

        for (auto it = mutationTools.begin(); it != mutationTools.end();)
        {
            if (kept (it->first, Statement::Kind::Mutation))
            {
                ++it;
                continue;
            }

            live.mutations.erase (it->first);
            failures.erase (it->first);
            mutationCalls.erase (it->first);
            it = mutationTools.erase (it);
        }
    }

    /** Each query's defaults (for querySnapshot) and refresh interval; a changed interval re-arms. */
    void Runtime::readQueryOptions (const ProgramSnapshot& snapshot)
    {
        for (const auto* s : snapshot.statements)
        {
            if (s->kind != Statement::Kind::Query)
                continue;

            auto& q = queries[s->name];
            const auto& args = s->value->children;
            q.defaults = args.size() > 2 ? evaluateExpression (*args[2], snapshot, library, functions, live) : juce::var();
            const auto seconds = args.size() > 3 ? refreshSecondsOf (evaluateExpression (*args[3], snapshot, library, functions, live)) : 0.0;

            if (! juce::exactlyEqual (seconds, q.refreshSeconds))
            {
                q.refreshSeconds = seconds;
                q.armedAt = -1.0;
            }
        }
    }

    /** Spec 6.1: call each query whose tool, args or read results changed since its last call. A
        query reading another waits for that one's result; a cycle never runs. */
    void Runtime::runQueries()
    {
        for (const auto& r : evaluated.requests)
        {
            if (r.mutation || r.inCycle)
                continue;

            juce::Array<juce::var> read;
            bool waiting = false;

            for (const auto& name : r.readsQueries)
            {
                const auto it = live.queryResults.find (name);
                waiting = waiting || it == live.queryResults.end();

                if (! waiting)
                    read.add (it->second);
            }

            auto& call = queries[r.statement];
            call.waiting = waiting;

            if (waiting)
                continue;

            const auto key = compactJson (juce::Array<juce::var> { r.tool, r.args, read });

            if (call.key == key && ! (call.needsRefetch && ! call.inFlight))
                continue;   // unchanged: in flight, answered, or failed until refetched; or a refetch is held

            call.key = key;
            startQuery (r);
        }
    }

    void Runtime::startQuery (const ToolRequest& r)
    {
        auto& q = queries[r.statement];
        const int generation = q.generation = ++nextCall;
        q.inFlight = q.needsRefetch = false;   // this call is the refetch any held one asked for
        const auto available = tools.toolNames();

        if (! available.contains (r.tool))   // case-sensitive (spec 6.4)
        {
            failures[r.statement] = toolFailure ("query", r.statement, r.tool, "tool-not-found", "Query tool \"" + r.tool + "\" not found",
                                                  available.isEmpty() ? juce::String() : "Available tools: " + available.joinIntoString (", "));
            return;
        }

        const std::weak_ptr<bool> token = alive;
        const auto statement = r.statement, tool = r.tool;
        const auto args = r.args.isVoid() ? juce::var (new juce::DynamicObject()) : r.args;
        q.inFlight = true;

        try
        {
            tools.call (tool, args, answerOnce ([this, token, statement, tool, generation] (ToolResult result)
            {
                if (! token.expired())
                    post ([this, statement, tool, generation, result] { finishQuery (statement, tool, generation, result); });
            }));
        }
        catch (...)
        {
            q.inFlight = false;
            failures[statement] = toolFailure ("query", statement, tool, "tool-error", "Query \"" + tool + "\" failed: the tool provider threw");
        }
    }

    /** A stale answer is dropped; a failure keeps the defaults or the last good data. */
    void Runtime::finishQuery (const juce::String& statement, const juce::String& tool, int generation, const ToolResult& result)
    {
        const auto it = queries.find (statement);

        if (it == queries.end() || it->second.generation != generation)
            return;

        it->second.inFlight = false;

        if (result.ok)
        {
            live.queryResults[statement] = result.data;
            failures.erase (statement);
        }
        else
        {
            const bool mcp = result.code == "mcp-error";
            failures[statement] = toolFailure ("query", statement, tool, mcp ? "mcp-error" : "tool-error",
                                                mcp ? "Query \"" + tool + "\" returned an error: " + result.message
                                                    : "Query \"" + tool + "\" failed: " + result.message);
        }

        // Spec 4.6: a refetch asked for while in flight waits for the stream to end (runQueries).
        if (const auto* r = findRequest (statement); ended && it->second.needsRefetch && r != nullptr && ! it->second.waiting)
            startQuery (*r);

        refresh();
    }

    void Runtime::tickQueries (double nowSeconds)
    {
        if (! ended || ! std::isfinite (nowSeconds))
            return;   // spec 4: nothing runs while streaming; a NaN or infinite clock is no time at all

        bool called = false;

        for (const auto& r : evaluated.requests)
        {
            const auto it = queries.find (r.statement);

            if (r.mutation || r.inCycle || it == queries.end() || it->second.refreshSeconds <= 0.0)
                continue;

            auto& q = it->second;

            if (q.armedAt < 0.0)
            {
                q.armedAt = nowSeconds;
                q.beats = 0.0;
                continue;
            }

            const auto beat = std::floor ((nowSeconds - q.armedAt) / q.refreshSeconds);   // a double: no cast to overflow

            if (beat <= q.beats)
                continue;

            q.beats = beat;

            if (q.waiting || q.inFlight)
                continue;   // a skipped beat, as setInterval's guard in the reference

            startQuery (r);
            called = true;
        }

        if (called)
            refresh();
    }

    const ToolRequest* Runtime::findRequest (const juce::String& statement) const
    {
        for (const auto& r : evaluated.requests)
            if (r.statement == statement)
                return &r;

        return nullptr;
    }

    bool Runtime::isMutation (const juce::String& statement) const
    {
        const auto* r = findRequest (statement);
        return r != nullptr && r->mutation;
    }

    /** Loading, or waiting on a query that is (the reference's isPending). */
    bool Runtime::isPending (const juce::String& statement, std::set<juce::String>& seen) const
    {
        const auto it = queries.find (statement);

        if (it == queries.end() || ! seen.insert (statement).second)
            return false;

        if (it->second.inFlight)
            return true;

        if (const auto* r = findRequest (statement); it->second.waiting && r != nullptr)
            for (const auto& name : r->readsQueries)
                if (isPending (name, seen))
                    return true;

        return false;
    }

    juce::var Runtime::querySnapshot() const
    {
        auto* out = new juce::DynamicObject();
        juce::Array<juce::var> loading, refetching, errors;

        for (const auto& r : evaluated.requests)
        {
            if (r.mutation)   // as the reference's rebuildSnapshot: the mutation's result, and its error
            {
                const auto m = live.mutations.find (r.statement);
                out->setProperty (r.statement, m != live.mutations.end() ? m->second : mutationResult ("idle"));

                if (const auto f = failures.find (r.statement); f != failures.end())
                    errors.add (queryErrorObject (f->second));

                continue;
            }

            const auto result = live.queryResults.find (r.statement);
            const auto q = queries.find (r.statement);
            out->setProperty (r.statement, result != live.queryResults.end() ? result->second
                                           : q != queries.end() ? q->second.defaults : juce::var());

            if (std::set<juce::String> seen; isPending (r.statement, seen))
            {
                loading.add (r.statement);

                if (result != live.queryResults.end())
                    refetching.add (r.statement);
            }

            if (const auto f = failures.find (r.statement); f != failures.end())
                errors.add (queryErrorObject (f->second));
        }

        out->setProperty ("__openui_loading", loading);
        out->setProperty ("__openui_refetching", refetching);
        out->setProperty ("__openui_errors", errors);
        return out;
    }

    std::vector<Diagnostic> Runtime::toolErrors() const
    {
        std::vector<Diagnostic> out;

        for (const auto& r : evaluated.requests)
            if (const auto it = failures.find (r.statement); it != failures.end())
                out.push_back (it->second);

        return out;
    }
}
