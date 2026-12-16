#pragma once

#include "Evaluator.h"
#include "Store.h"
#include "Tools.h"
#include "Values.h"

#include <deque>
#include <memory>
#include <set>
#include <utility>
#include <vector>

namespace openui::lang
{
    /** Spec 6.3: what an action sends the host. `formName` is empty outside a form. */
    struct HostEvent
    {
        juce::String type, humanFriendlyMessage, formName;
        juce::var params, formState;
    };

    /** Who wrote a `$variable`: a control (setState, a field), an action's `@Set`, an action's `@Reset`, or the host. */
    enum class WriteSource { control, action, reset, host };

    /** Design 6.7: one program's stream, state store and queries, on one thread, never blocking.
        Every entry point queues its work and drains the queue in a loop, so a provider that answers
        inside `call`, or an `onChange` that writes state, never re-enters an update half-way.

        Destruction: `onChange` and `onEvent` (and anything they call) may destroy the Runtime. It
        then returns at once without touching itself, and the work still queued is dropped. A
        ToolProvider's `call` must not destroy it; the `done` it was given may be called later, also
        after the Runtime is gone (then ignored), and only its first call counts. */
    class Runtime
    {
    public:
        Runtime (Library, FunctionMap, ToolProvider&);
        ~Runtime();

        /** Called after each re-evaluation. It may call back into the runtime. */
        std::function<void()> onChange;

        /** Fires once per change of a `$variable`'s stored value, after it is stored (an unchanged write fires
            nothing). `value` is what is stored now. A `Reset` of a host-owned name changes nothing in the store
            and always fires once with a void value: the host decides what it becomes. Never fires for declared
            defaults. May call back into the runtime. */
        std::function<void (const juce::String& name, const juce::var& value, WriteSource)> onStateWrite;

        /** Called for each host event an action sends (spec 6.3). It may call back into the runtime. */
        std::function<void (const HostEvent&)> onEvent;

        /** A response streams in. After end(), a push starts a new program (spec 4 rule 7). During a
            patch, a push first ends the patch (as endPatch()), then starts a new program: the merged
            program is shown for that moment (queries may start, onChange fires), then replaced. */
        void push (const juce::String& chunk);
        void end();
        void applyPersisted (const juce::var& saved);

        /** A follow-up reply that edits the program by statement name (spec 7; decision 005, design
            6.6). While it streams, current() is mergeProvisional (program, patch so far) parsed with
            no end: finished patch statements show at once, nothing is deleted or removed, and no
            query or mutation runs. endPatch() runs mergeProgram once and ends the stream. The store
            is never cleared. pushPatch and endPatch outside a patch do nothing. beginPatch() while
            a response still streams first ends that stream, as end() would. A mutation's tool is
            updated only at endPatch(): an answer arriving mid-patch, for a mutation whose tool the
            patch changes, is accepted under the old tool, and the mutation resets at endPatch(). */
        void beginPatch();
        void pushPatch (const juce::String& chunk);
        void endPatch();

        /** beginPatch(); pushPatch (text); endPatch(), as one queued task: called while the queue
            drains (from onChange, say), it runs after the work already queued, not at once. */
        void applyPatch (const juce::String& text);

        /** The program's source as shown now: the response text, or the merged text while and after a
            patch. A patch merges into this. */
        juce::String programText() const  { return program; }

        const Evaluated& current() const  { return evaluated; }
        const Store& store() const  { return state; }

        void setState (const juce::String& name, const juce::var&);

        /** Names (store keys, with the `$`) whose value the host owns: a declared default never reaches them, on
            any parse or re-parse. Replaces the previous set. */
        void setHostOwned (const juce::StringArray& names);

        /** As setState, but the write is the host's (source `host`). */
        void setHostState (const juce::String& name, const juce::var&);

        /** Many host writes as one task: each name as setHostState (an unchanged value fires nothing), then one evaluation
            if any changed, not one per name (final review I1: a preset recall, a frame of meters). */
        void setHostStates (std::vector<std::pair<juce::String, juce::var>>);

        /** Adds a diagnostic the host can read with actionErrors() (a wrong-kind write, say). Cleared by the next trigger. */
        void reportHostDiagnostic (const Diagnostic&);

        /** A person typed into a field (spec 5.3; form "" is page level). Parameters are in the
            order of Store::setField: form, field, componentType, value. A field whose value prop is
            bound to a `$variable` (spec 5.2) writes that variable instead, so it is stored once. */
        void setFieldValue (const juce::String& form, const juce::String& field,
                            const juce::String& componentType, const juce::var& value);

        /** A renderer (re-)registers a field (m3-rulings.md Ruling 7 and its carry): `var` not empty, a named
            form's field reads that `$variable` (Store::bindField; page level needs no entry); `var`
            empty, the field holds `value` as a plain field (Store::setField). Writes no `$variable`,
            evaluates nothing and calls no callback, so a renderer may call it during a pass. */
        void bindField (const juce::String& form, const juce::String& field, const juce::String& componentType,
                        const juce::String& var, const juce::var& value);

        /** m3-rulings.md Ruling 24 (carrying m3-rulings.md Ruling 23's rule). A field whose `$variable` binding arrived after a person typed into it asks to carry `value` into
            `var`. It is only queued: a renderer calls this during a pass, and writing a variable evaluates, which must not
            happen under the pass. Registers the binding at once (as bindField). `settleCarries` writes it. */
        void carryField (const juce::String& form, const juce::String& field, const juce::String& componentType,
                         const juce::String& var, const juce::var& value);

        /** Writes the queued carries through the state path (setState's: touched, evaluated, `onChange`), each only if
            `var` is not touched (a person or an action wrote it; then the variable wins) and the value is not void.
            Call after a pass. Deletion-safe as `post`: touch nothing of the runtime afterwards. */
        void settleCarries();

        /** A person typed into a plain (unbound) field. As setFieldValue, but the field is not looked up in the tree: a
            renderer knows its own binding, and a same-named field elsewhere must not redirect the write to its variable. */
        void setPlainField (const juce::String& form, const juce::String& field, const juce::String& componentType,
                            const juce::var& value);

        /** m3-rulings.md Ruling 24: true while statement `name` is the open tail of the stream (a bracket or string still open). A
            component in an open statement has no final name or binding yet and writes nothing to the store. */
        bool isStatementOpen (const juce::String& name)  { return parser.isOpen (name); }

        /** True while the work queue is draining: inside an onEvent, an onChange or a tool callback. */
        bool isDraining() const  { return draining; }

        /** A component's action ran (the reference's triggerAction; design 6.7). An ActionValue runs
            its steps in order; anything else, a plain list included, sends `continue_conversation`
            with `label`. While a fenced response still streams (until end(), even after its `end`
            line), does nothing. While an unfenced one streams, an `@Run` on a mutation does not call
            the tool and stops the rest of the plan with no diagnostic, as in the reference. */
        void trigger (const juce::String& label, const juce::String& formName, const juce::var& action);

        /** The `runtime-error`s of the last trigger: a `@Set` value or mutation args that failed to
            evaluate (each stops its action). */
        const std::vector<Diagnostic>& actionErrors() const  { return actionFailures; }

        /** True when `statement` is a `Mutation(...)` of the current program; false for a `Query` and
            for a name that is not a request. For a component deciding whether an `@Run` is a mutation
            (the reference's `refType === "mutation"`). */
        bool isMutation (const juce::String& statement) const;

        /** Query and mutation failures in statement order: tool-not-found (hint lists toolNames()),
            tool-error, mcp-error, each with toolName and source "query" or "mutation". */
        std::vector<Diagnostic> toolErrors() const;

        /** Spec 6.1 refresh intervals. `lang/` has no timer (it is juce_core only), so the host MUST
            call this from its own timer, often enough for the shortest interval (a JUCE host: a
            juce::Timer on the message thread, passing Time::getMillisecondCounterHiRes() / 1000).
            As the reference's setInterval: the first tick after the stream ends arms a query's
            interval; it then runs on every `refreshSeconds` beat, skipping a beat while its call is
            in flight or it waits on another query. Never while streaming, never for a cycle. */
        void tick (double nowSeconds);

        /** Fetches a query again with its current args (for @Run on a query, and retrying a failed
            one). In flight: runs once more after that answer. Waiting or streaming: does nothing. */
        void refetch (const juce::String& statement);

        /** The reference's QuerySnapshot, for the host only; expressions cannot read it (spec 6.1):
            each query's result (or defaults) and each mutation's `{ status, data, error }` (as the
            reference's queryManager) by statement name, plus `__openui_loading` (in flight,
            or waiting on a loading query), `__openui_refetching` (loading after a first result)
            and `__openui_errors` (spec 8.3 error objects, queries' and mutations'). */
        juce::var querySnapshot() const;

    private:
        struct QueryCall
        {
            juce::String key;     // tool, args and the read queries' results of the last call
            int generation = 0;   // from Runtime::nextCall; an answer for an older one is stale
            bool inFlight = false, waiting = false, needsRefetch = false;
            juce::var defaults;
            double refreshSeconds = 0.0, armedAt = -1.0;   // armedAt < 0: not armed
            double beats = 0.0;   // beats since armed; a double, so a far tick never overflows
        };

        void post (std::function<void()>);
        void endStream();
        void finishPatch();
        void refresh();
        void showProgram (const juce::String& text, bool finished);
        bool resetChangedMutations();
        void pruneDeletedRequests();

        void runSteps (const juce::var& action, size_t from, const juce::String& formName);
        bool writeState (const ActionStep&);
        bool notifyWrite (const juce::String& name, const juce::var& value, WriteSource);   // false: destroyed by the callback
        void sendStepEvent (const ActionStep&, const juce::String& formName);
        void sendEvent (HostEvent);
        bool keepRuntimeErrors (const std::vector<Diagnostic>&);

        void refetchQuery (const juce::String& statement);
        void runMutation (const juce::String& statement, std::function<void()> onSuccess);
        void finishMutation (const juce::String& statement, const juce::String& tool, int generation, const ToolResult&,
                             const std::function<void()>& onSuccess);
        void readQueryOptions (const ProgramSnapshot&);
        void runQueries();
        void startQuery (const ToolRequest&);
        void finishQuery (const juce::String& statement, const juce::String& tool, int generation, const ToolResult&);
        void tickQueries (double nowSeconds);
        const ToolRequest* findRequest (const juce::String& statement) const;
        bool isPending (const juce::String& statement, std::set<juce::String>& seen) const;

        Library library;
        FunctionMap functions;
        ToolProvider& tools;

        StreamParser parser;
        Store state;
        Evaluated evaluated;
        LiveInputs live;
        juce::String streamText;   // the current stream's raw text (a patch's, while patching), for the fenced-response check
        juce::String program;      // programText()
        juce::String patchBase;    // the program a streaming patch merges into
        bool ended = false, patching = false;
        std::map<juce::String, juce::String> mutationTools;   // statement -> the tool its state belongs to

        std::map<juce::String, QueryCall> queries;
        std::map<juce::String, int> mutationCalls;   // statement -> its latest call's number; pruned with the statement
        int nextCall = 0;   // numbers every query and mutation call, never reset: a pruned statement's late answer cannot match a new call
        std::map<juce::String, Diagnostic> failures;   // statement -> its query's or mutation's last failure
        std::vector<Diagnostic> actionFailures;

        struct Carry { juce::String form, field, componentType, var; juce::var value; };
        std::vector<Carry> carries;

        std::deque<std::function<void()>> work;
        bool draining = false;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);   // a late answer after destruction is ignored

        // A copy would share `alive` with the original, and its callbacks would capture the original's this.
        JUCE_DECLARE_NON_COPYABLE (Runtime)
    };
}
