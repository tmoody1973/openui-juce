#include "RuntimeTestSupport.h"

using namespace openui::lang;
using namespace runtime_tests;

class RuntimeTests final : public juce::UnitTest
{
public:
    RuntimeTests() : juce::UnitTest ("Runtime", "lang") {}

    void runTest() override
    {
        const auto lib = Library::fromJson (juce::JSON::parse (juce::File (OPENUI_FIXTURES_DIR).getChildFile ("library.json")));
        expect (lib.has_value(), "the fixture library parses");

        const auto program006 = fixtureProgram ("006-query-rerun-on-state");
        expect (program006.isNotEmpty(), "actions/006 input.oui loads");

        const auto ticketCount = [] (const Runtime& rt) { return rt.current().root["children"][1]["value"]; };

        beginTest ("loading actions/006 calls listTickets {status:\"open\"} once, after the stream ends");
        {
            RecordingProvider tools;
            tools.answer = [] (const juce::String&, const juce::var&) { return okResult (R"({"rows": []})"); };
            Runtime rt (*lib, {}, tools);
            rt.push (program006);
            expect (tools.calls.empty(), "spec 4: queries wait for the stream to end");
            rt.end();
            expectEquals ((int) tools.calls.size(), 1);
            expectEquals (tools.calls[0].first, juce::String ("listTickets"));
            expectEquals (compact (tools.calls[0].second), juce::String (R"({"status":"open"})"));

            rt.setState ("$status", "open");   // same args: no second call
            expectEquals ((int) tools.calls.size(), 1);
        }

        beginTest ("setState (\"$status\", \"closed\") calls it again with {status:\"closed\"}");
        {
            RecordingProvider tools;
            tools.answer = [] (const juce::String&, const juce::var&) { return okResult (R"({"rows": []})"); };
            Runtime rt (*lib, {}, tools);
            rt.push (program006);
            rt.end();
            rt.setState ("$status", "closed");
            expectEquals ((int) tools.calls.size(), 2);
            expectEquals (compact (tools.calls[1].second), juce::String (R"({"status":"closed"})"));
            expectEquals (rt.store().get ("$status").toString(), juce::String ("closed"));
            expect (rt.toolErrors().empty());
        }

        beginTest ("a query reading another waits for its result");
        {
            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            rt.push ("root = Stack([Metric(\"n\", b.n)])\n"
                     "a = Query(\"first\", {}, {id: 0})\n"
                     "b = Query(\"second\", {id: a.id}, {n: 0})\n");
            rt.end();
            expectEquals ((int) tools.calls.size(), 1);
            expectEquals (tools.calls[0].first, juce::String ("first"));

            tools.pending[0] (okResult (R"({"id": 7})"));
            expectEquals ((int) tools.calls.size(), 2);
            expectEquals (tools.calls[1].first, juce::String ("second"));
            expectEquals (compact (tools.calls[1].second), juce::String (R"({"id":7})"));
        }

        beginTest ("the previous result stays while in flight; a result for stale args is dropped");
        {
            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            rt.push (program006);
            rt.end();
            tools.pending[0] (okResult (R"({"rows": [1]})"));
            expectEquals ((int) ticketCount (rt), 1);

            rt.setState ("$status", "closed");
            rt.setState ("$status", "held");
            expectEquals ((int) tools.calls.size(), 3);
            expectEquals ((int) ticketCount (rt), 1);   // previous result while in flight

            tools.pending[1] (okResult (R"({"rows": [1, 2]})"));   // "closed": stale
            expectEquals ((int) ticketCount (rt), 1);

            tools.pending[2] (okResult (R"({"rows": [1, 2, 3]})"));
            expectEquals ((int) ticketCount (rt), 3);
        }

        beginTest ("a failed fetch keeps the last good data and reports tool-error with toolName");
        {
            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            rt.push (program006);
            rt.end();
            tools.pending[0] (okResult (R"({"rows": [1, 2]})"));
            rt.setState ("$status", "closed");
            tools.pending[1] ({ false, {}, "tool-error", "backend down" });
            expectEquals ((int) ticketCount (rt), 2);

            const auto errors = rt.toolErrors();
            expectEquals ((int) errors.size(), 1);

            if (! errors.empty())
            {
                expectEquals (errors[0].code, juce::String ("tool-error"));
                expectEquals (errors[0].statementId, juce::String ("tickets"));
                expectEquals (errors[0].toolName, juce::String ("listTickets"));
                expect (errors[0].message.contains ("backend down"), errors[0].message);
            }
        }

        beginTest ("synchronousProviderDoesNotReenter");   // Review Focus 2
        {
            RecordingProvider tools;
            int depth = 0, maxDepth = 0, changes = 0;
            bool wrote = false;
            tools.answer = [&] (const juce::String&, const juce::var& args)
            {
                maxDepth = juce::jmax (maxDepth, depth);
                return okResult (args["status"] == juce::var ("closed") ? R"({"rows": [1, 2]})" : R"({"rows": []})");
            };

            Runtime rt (*lib, {}, tools);
            rt.onChange = [&]
            {
                ++changes;
                ++depth;

                if (! wrote && tools.calls.size() == 1)   // the provider has already answered inside call
                {
                    wrote = true;
                    rt.setState ("$status", "closed");
                }

                --depth;
            };

            rt.push (program006);
            rt.end();
            expectEquals (maxDepth, 0, "the provider was called from inside onChange");
            expect (changes > 0);
            expectEquals ((int) tools.calls.size(), 2);
            expectEquals (rt.store().get ("$status").toString(), juce::String ("closed"));
            expectEquals ((int) ticketCount (rt), 2);
        }

        beginTest ("a missing tool gives one tool-not-found with the hint, and never calls the provider");
        {
            RecordingProvider tools;
            tools.names = { "listUsers", "listTeams" };
            Runtime rt (*lib, {}, tools);
            rt.push (program006);
            rt.end();
            rt.setState ("$status", "open");
            expect (tools.calls.empty());

            const auto errors = rt.toolErrors();
            expectEquals ((int) errors.size(), 1);

            if (! errors.empty())
            {
                expectEquals (errors[0].code, juce::String ("tool-not-found"));
                expectEquals (errors[0].source, juce::String ("query"));
                expectEquals (errors[0].statementId, juce::String ("tickets"));
                expectEquals (errors[0].toolName, juce::String ("listTickets"));
                expect (errors[0].hint.contains ("listUsers") && errors[0].hint.contains ("listTeams"), errors[0].hint);
            }

            expectEquals ((int) ticketCount (rt), 0);   // keeps its defaults
        }

        beginTest ("persisted state is applied over the defaults");
        {
            RecordingProvider tools;
            tools.answer = [] (const juce::String&, const juce::var&) { return okResult (R"({"rows": []})"); };
            Runtime rt (*lib, {}, tools);
            rt.applyPersisted (juce::JSON::parse (R"({"$status": "closed"})"));
            rt.push (program006);
            rt.end();
            expectEquals ((int) tools.calls.size(), 1);
            expectEquals (compact (tools.calls[0].second), juce::String (R"({"status":"closed"})"));
        }

        runFetchStateTests (*lib, program006);
        runPatchTests (*lib, program006);
    }

    /** One statement per line: name -> its text. Enough for single-line programs. */
    static std::map<juce::String, juce::String> statementTexts (const juce::String& program)
    {
        std::map<juce::String, juce::String> out;

        for (const auto& line : juce::StringArray::fromLines (program))
            if (line.contains (" = "))
                out[line.upToFirstOccurrenceOf (" = ", false, false).trim()] = line.trimEnd();

        return out;
    }

    /** Decision 005 and design 6.6: a follow-up reply edits the panel while it streams. */
    void runPatchTests (const Library& lib, const juce::String& program006)
    {
        const auto ticketCount = [] (const Runtime& rt) { return rt.current().root["children"][1]["value"]; };
        const auto textOf = [] (const Runtime& rt, int i)
        {
            const auto children = rt.current().root["children"];
            return i < children.size() ? children[i]["text"].toString() : juce::String ("(none)");
        };

        beginTest ("editing/001's patch a character at a time: finished text is only replaced by finished spans");
        {
            const auto dir = juce::File (OPENUI_FIXTURES_DIR).getChildFile ("editing/001-replace-and-add");
            const auto input = dir.getChildFile ("input.oui").loadFileAsString();
            const auto patch = dir.getChildFile ("patch.oui").loadFileAsString();
            const auto original = statementTexts (input);
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push (input);
            rt.end();
            expectEquals (rt.programText(), input);
            rt.beginPatch();

            for (int i = 0; i <= patch.length(); ++i)
            {
                if (i > 0)
                    rt.pushPatch (patch.substring (i - 1, i));

                // Spec 4 rule 1: a span is finished once its ending newline has arrived.
                // upToLastOccurrenceOf returns the whole text when there is no newline yet: then nothing is finished.
                const auto soFar = patch.substring (0, i);
                const auto finished = soFar.containsChar ('\n')
                                        ? juce::StringArray::fromLines (soFar.upToLastOccurrenceOf ("\n", false, false))
                                        : juce::StringArray();
                const auto now = statementTexts (rt.programText());

                for (const auto& [name, text] : original)
                {
                    const auto it = now.find (name);
                    const bool kept = it != now.end() && (it->second == text || finished.contains (it->second));
                    expect (kept, name + " after " + juce::String (i) + " characters: "
                                      + (it == now.end() ? juce::String ("missing") : it->second));
                    expect (! rt.current().unresolved.contains (name), name + " unresolved after " + juce::String (i));
                }

                expectEquals (textOf (rt, 1), juce::String ("B"));
            }

            expectEquals (textOf (rt, 0), juce::String ("A2"), "the edit shows before the patch ends");
            expectEquals (textOf (rt, 2), juce::String ("C"));
            rt.endPatch();
            expectEquals (rt.programText(), mergeProgram (input, patch));
            expect (rt.current().unresolved.isEmpty() && rt.current().errors.empty());
        }

        beginTest ("typedValueSurvivesPatch");   // Review Focus 3
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push ("$q = \"\"\n$x = 1\nroot = Stack([search])\nsearch = Input(\"search\", \"Search\", $q)\n");
            rt.end();
            rt.setFieldValue ({}, "search", "input", "late");
            rt.applyPatch ("$q = \"x\"\n$x = null\n");
            expectEquals (rt.store().get ("$q").toString(), juce::String ("late"), "a typed value outlives a new default");
            expect (rt.programText().contains ("$q = \"x\"") && ! rt.programText().contains ("$x ="), rt.programText());
            expectEquals ((int) rt.store().get ("$x"), 1, "deleting a declaration keeps its store key (spec 5.1)");
        }

        beginTest ("queries wait for the patch to end; results stay visible; unchanged args are not called again");
        {
            RecordingProvider tools;
            tools.answer = [] (const juce::String&, const juce::var&) { return okResult (R"({"rows": [1]})"); };
            Runtime rt (lib, {}, tools);
            rt.push (program006);
            rt.end();
            expectEquals ((int) tools.calls.size(), 1);

            rt.beginPatch();
            rt.pushPatch ("filter = Input(\"status\", \"Filter\", $status)\n");
            expectEquals ((int) ticketCount (rt), 1, "the last result while the patch streams");
            rt.endPatch();
            expectEquals ((int) tools.calls.size(), 1, "args unchanged by the patch: no second call");

            rt.beginPatch();
            rt.pushPatch ("tickets = Query(\"listTickets\", {status: \"all\"}, {rows: []})\n");
            expectEquals ((int) tools.calls.size(), 1, "spec 4.6: no call while the patch streams");
            expectEquals ((int) ticketCount (rt), 1);
            rt.endPatch();
            expectEquals ((int) tools.calls.size(), 2);
            expectEquals (compact (tools.calls.back().second), juce::String (R"({"status":"all"})"));
        }

        beginTest ("a refetch held while in flight waits for the stream to end");   // Task 10 carry-forward
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push (program006);
            rt.end();
            rt.refetch ("tickets");   // in flight: held for the answer
            rt.beginPatch();
            tools.pending[0] (okResult (R"({"rows": [1, 2]})"));
            expectEquals ((int) tools.calls.size(), 1, "spec 4.6: not called while a patch streams");
            expectEquals ((int) ticketCount (rt), 2);
            rt.endPatch();
            expectEquals ((int) tools.calls.size(), 2, "the held refetch runs once the patch ends");

            RecordingProvider streamTools;
            Runtime again (lib, {}, streamTools);
            again.push (program006);
            again.end();
            again.refetch ("tickets");
            again.push (program006);   // a new stream
            streamTools.pending[0] (okResult (R"({"rows": []})"));
            expectEquals ((int) streamTools.calls.size(), 1, "spec 4.6: not called while a response streams");
            again.end();
            expectEquals ((int) streamTools.calls.size(), 2);
        }

        beginTest ("a patch that changes a mutation's tool resets it to idle");   // Task 11 carry-forward
        {
            RecordingProvider tools;
            tools.names.add ("createTicket");
            tools.answer = [] (const juce::String&, const juce::var&) { return ToolResult { false, {}, "tool-error", "backend down" }; };
            Runtime rt (lib, {}, tools);
            rt.push (fixtureProgram ("007-mutation-run"));
            rt.end();
            rt.trigger ("Create", {}, rt.current().root["children"][0]["action"]);
            expectEquals (rt.querySnapshot()["newTicket"]["status"].toString(), juce::String ("error"));

            rt.applyPatch ("newTicket = Mutation(\"createTicket\", {title: \"Other\"})\n");
            expectEquals (rt.querySnapshot()["newTicket"]["status"].toString(), juce::String ("error"), "same tool: kept");
            expectEquals ((int) rt.toolErrors().size(), 1);

            rt.applyPatch ("newTicket = Mutation(\"fileTicket\", {title: $title})\n");
            expectEquals (compact (rt.querySnapshot()["newTicket"]), juce::String (R"({"status":"idle","data":null,"error":null})"));
            expect (rt.toolErrors().empty(), "the old tool's failure is cleared");
        }
    }

    void runFetchStateTests (const Library& lib, const juce::String& program006)
    {
        const auto ids = [] (const juce::var& list) { return compact (list); };
        const juce::String refreshing = "root = Stack([Metric(\"n\", @Count(t.rows))])\n"
                                        "t = Query(\"listTickets\", {}, {rows: []}, 5)\n";

        beginTest ("tick: a refresh interval calls the query again, skipping a beat while in flight");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push (refreshing);
            rt.end();
            expectEquals ((int) tools.calls.size(), 1);
            rt.tick (0.0);                                   // arms the interval
            tools.pending[0] (okResult (R"({"rows": [1]})"));
            rt.tick (4.9);
            expectEquals ((int) tools.calls.size(), 1);
            rt.tick (5.0);
            expectEquals ((int) tools.calls.size(), 2);
            expectEquals (compact (tools.calls[1].second), juce::String ("{}"));
            rt.tick (10.0);                                  // the call from 5 s is still in flight
            expectEquals ((int) tools.calls.size(), 2);
            tools.pending[1] (okResult (R"({"rows": [1, 2]})"));
            rt.tick (15.0);
            expectEquals ((int) tools.calls.size(), 3);
        }

        beginTest ("tick: no refresh while streaming, and none for a query waiting on another");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push (refreshing + "w = Query(\"second\", {n: a.x}, {}, 1)\na = Query(\"first\", {}, {x: 0})\n");
            rt.tick (0.0);
            rt.tick (10.0);
            expect (tools.calls.empty(), "spec 4: nothing runs while streaming");
            rt.end();
            expectEquals ((int) tools.calls.size(), 2);      // t and a; w waits for a
            rt.tick (20.0);
            rt.tick (30.0);
            for (const auto& c : tools.calls)
                expect (c.first != "second", "a waiting query is not refreshed");
        }

        beginTest ("querySnapshot: __openui_loading while in flight (and for a reader waiting on it), then empty");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push (program006);
            rt.end();
            auto snap = rt.querySnapshot();
            expectEquals (ids (snap["__openui_loading"]), juce::String (R"(["tickets"])"));
            expectEquals (ids (snap["__openui_refetching"]), juce::String ("[]"));
            expectEquals (ids (snap["__openui_errors"]), juce::String ("[]"));
            expectEquals (compact (snap["tickets"]), juce::String (R"({"rows":[]})"));   // the defaults before a result
            tools.pending[0] (okResult (R"({"rows": [4]})"));
            snap = rt.querySnapshot();
            expectEquals (ids (snap["__openui_loading"]), juce::String ("[]"));
            expectEquals (compact (snap["tickets"]), juce::String (R"({"rows":[4]})"));

            RecordingProvider chained;
            Runtime rt2 (lib, {}, chained);
            rt2.push ("root = Stack([Metric(\"n\", b.n)])\na = Query(\"first\", {}, {id: 0})\nb = Query(\"second\", {id: a.id}, {n: 0})\n");
            rt2.end();
            expectEquals (ids (rt2.querySnapshot()["__openui_loading"]), juce::String (R"(["a","b"])"));
        }

        beginTest ("querySnapshot: __openui_refetching for a call after the first result");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push (program006);
            rt.end();
            tools.pending[0] (okResult (R"({"rows": []})"));
            rt.setState ("$status", "closed");
            const auto snap = rt.querySnapshot();
            expectEquals (ids (snap["__openui_loading"]), juce::String (R"(["tickets"])"));
            expectEquals (ids (snap["__openui_refetching"]), juce::String (R"(["tickets"])"));
            tools.pending[1] (okResult (R"({"rows": []})"));
            expectEquals (ids (rt.querySnapshot()["__openui_refetching"]), juce::String ("[]"));
        }

        beginTest ("querySnapshot: __openui_errors set on a failed fetch, cleared on success; refetch retries");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push (program006);
            rt.end();
            tools.pending[0] ({ false, {}, "tool-error", "backend down" });
            const auto errors = rt.querySnapshot()["__openui_errors"];
            expectEquals (errors.size(), 1);
            expectEquals (errors[0]["code"].toString(), juce::String ("tool-error"));
            expectEquals (errors[0]["source"].toString(), juce::String ("query"));
            expectEquals (errors[0]["statementId"].toString(), juce::String ("tickets"));
            expectEquals (errors[0]["toolName"].toString(), juce::String ("listTickets"));

            rt.setState ("$status", "open");                 // same args: a failure is not retried by itself
            expectEquals ((int) tools.calls.size(), 1);
            rt.refetch ("tickets");
            expectEquals ((int) tools.calls.size(), 2);
            rt.refetch ("tickets");                          // in flight: runs once more after this answer
            expectEquals ((int) tools.calls.size(), 2);
            tools.pending[1] (okResult (R"({"rows": [1]})"));
            expectEquals (ids (rt.querySnapshot()["__openui_errors"]), juce::String ("[]"));
            expectEquals ((int) tools.calls.size(), 3);
        }

        beginTest ("expressions cannot read the fetch-state keys");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push ("root = Stack([Metric(\"n\", __openui_loading), Metric(\"m\", $__openui_loading)])\n"
                     "t = Query(\"listTickets\", {}, {rows: []})\n");
            rt.end();
            expectEquals (ids (rt.querySnapshot()["__openui_loading"]), juce::String (R"(["t"])"));
            // Both reads are null while t loads, so each Metric drops with null-required at /value.
            const auto& errors = rt.current().errors;
            expectEquals ((int) errors.size(), 2);

            for (const auto& d : errors)
                expect (d.code == "null-required" && d.path == "/value", d.code + " " + d.path);

            expect (isNull (rt.store().get ("$__openui_loading")), "the store does not hold the fetch state");
            expect (rt.current().unresolved.contains ("__openui_loading"));
        }
    }
};

static RuntimeTests runtimeTests;
