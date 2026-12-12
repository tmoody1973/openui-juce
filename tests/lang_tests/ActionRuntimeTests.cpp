#include "RuntimeTestSupport.h"

using namespace openui::lang;
using namespace runtime_tests;

// The runtime's actions, fields and clicks while streaming (split from RuntimeTests.cpp).
class ActionRuntimeTests final : public juce::UnitTest
{
public:
    ActionRuntimeTests() : juce::UnitTest ("Runtime actions", "lang") {}

    void runTest() override
    {
        const auto lib = Library::fromJson (juce::JSON::parse (juce::File (OPENUI_FIXTURES_DIR).getChildFile ("library.json")));
        expect (lib.has_value(), "the fixture library parses");
        runActionTests (*lib);
        runFieldAndStreamTests (*lib);
    }

    /** The action prop of the root Stack's child `i`. */
    static juce::var actionOf (const Runtime& rt, int i)  { return rt.current().root["children"][i]["action"]; }

private:
    void runActionTests (const Library& lib)
    {
        const auto load = [] (Runtime& rt, const char* folder) { rt.push (fixtureProgram (folder)); rt.end(); };

        beginTest ("actions/004: @Set then @ToAssistant: the event's formState already shows the new value");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            std::vector<HostEvent> events;
            rt.onEvent = [&] (const HostEvent& e) { events.push_back (e); };
            load (rt, "004-event-form-state-per-action");
            rt.trigger ("Send", {}, actionOf (rt, 0));
            expectEquals ((int) events.size(), 1);

            if (! events.empty())
            {
                expectEquals (events[0].type, juce::String ("continue_conversation"));
                expectEquals (events[0].humanFriendlyMessage, juce::String ("Send"));
                expectEquals (compact (events[0].formState), juce::String (R"({"$note":"new"})"));
                expectEquals (compact (events[0].params), juce::String ("{}"));
                expect (events[0].formName.isEmpty());
            }

            expectEquals (rt.store().get ("$note").toString(), juce::String ("new"));
        }

        beginTest ("actions/008: a missing mutation tool stops the plan: no event, no tool call");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            int events = 0;
            rt.onEvent = [&] (const HostEvent&) { ++events; };
            load (rt, "008-tool-not-found-stops-plan");
            rt.trigger ("Create", {}, actionOf (rt, 0));
            expectEquals (events, 0);
            expect (tools.calls.empty());

            const auto errors = rt.toolErrors();
            expectEquals ((int) errors.size(), 1);

            if (! errors.empty())
            {
                expectEquals (errors[0].code, juce::String ("tool-not-found"));
                expectEquals (errors[0].source, juce::String ("mutation"));
                expectEquals (errors[0].statementId, juce::String ("newTicket"));
                expectEquals (errors[0].toolName, juce::String ("createTicket"));
            }

            const auto snap = rt.querySnapshot();
            expectEquals (snap["newTicket"]["status"].toString(), juce::String ("error"));
            expectEquals (snap["__openui_errors"].size(), 1);
        }

        beginTest ("actions/003: @ToAssistant context reaches params.context unchanged, 0 included");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            std::vector<HostEvent> events;
            rt.onEvent = [&] (const HostEvent& e) { events.push_back (e); };
            load (rt, "003-event-context-any-value");
            rt.trigger ("Save", {}, actionOf (rt, 0));
            rt.trigger ("Zero", {}, actionOf (rt, 1));
            expectEquals ((int) events.size(), 2);

            if (events.size() == 2)
            {
                expect (sameJson (events[0].params, R"({"context":{"orderId":42,"tags":["rush"]}})"), compact (events[0].params));
                expectEquals (events[0].humanFriendlyMessage, juce::String ("Save order"));
                expect (sameJson (events[1].params, R"({"context":0})") && events[1].params.hasProperty ("context"), compact (events[1].params));
            }
        }

        beginTest ("actions/001, 002, 009, 011: Reset, OpenUrl, a library action, a plain list and no action");
        {
            RecordingProvider tools;
            std::vector<HostEvent> events;
            Runtime rt (lib, {}, tools);
            rt.onEvent = [&] (const HostEvent& e) { events.push_back (e); };
            load (rt, "001-several-actions");
            rt.trigger ("Bump", {}, actionOf (rt, 0));
            expectEquals ((int) rt.store().get ("$m"), 9);
            rt.trigger ("Go", {}, actionOf (rt, 1));
            expectEquals ((int) rt.store().get ("$n"), 5);
            expectEquals ((int) rt.store().get ("$m"), 7);   // back to its declared default
            expectEquals ((int) events.size(), 1);

            Runtime docs (lib, {}, tools);
            docs.onEvent = rt.onEvent;
            load (docs, "002-one-action");
            docs.trigger ("Docs", {}, actionOf (docs, 2));
            expectEquals (last (events).type, juce::String ("open_url"));
            expectEquals (compact (last (events).params), juce::String (R"({"url":"https://openui.com"})"));
            expect (last (events).humanFriendlyMessage.isEmpty());

            Runtime copy (lib, {}, tools);
            copy.onEvent = rt.onEvent;
            load (copy, "009-custom-action");
            copy.trigger ("Copy", {}, actionOf (copy, 0));
            expectEquals (last (events).type, juce::String ("CopyToClipboard"));
            expectEquals (compact (last (events).params), juce::String (R"({"text":"hello"})"));
            expect (last (events).humanFriendlyMessage.isEmpty());

            Runtime list (lib, {}, tools);
            list.onEvent = rt.onEvent;
            load (list, "011-action-list-is-data");
            list.trigger ("Save", {}, actionOf (list, 0));   // a plain list is data: the default path
            expectEquals (last (events).type, juce::String ("continue_conversation"));
            expectEquals (last (events).humanFriendlyMessage, juce::String ("Save"));
            expect (! (bool) list.store().get ("$saved"), "the list's @Set did not run");

            list.trigger ("Plain", {}, {});
            expectEquals (last (events).humanFriendlyMessage, juce::String ("Plain"));
            expectEquals (compact (last (events).params), juce::String ("{}"));
        }

        beginTest ("actions/007: @Run calls the mutation with the current args; status idle -> success in the snapshot");
        {
            RecordingProvider tools;
            tools.names.add ("createTicket");
            tools.answer = [] (const juce::String&, const juce::var&) { return okResult (R"({"id": 7})"); };
            Runtime rt (lib, {}, tools);
            std::vector<HostEvent> events;
            rt.onEvent = [&] (const HostEvent& e) { events.push_back (e); };
            load (rt, "007-mutation-run");
            expectEquals (compact (rt.querySnapshot()["newTicket"]), juce::String (R"({"status":"idle","data":null,"error":null})"));
            rt.setState ("$title", "Crash");
            rt.trigger ("Create", {}, actionOf (rt, 0));
            expectEquals ((int) tools.calls.size(), 1);
            expectEquals (compact (tools.calls.empty() ? juce::var() : tools.calls[0].second), juce::String (R"({"title":"Crash"})"));
            expectEquals ((int) events.size(), 1);
            expectEquals (compact (rt.querySnapshot()["newTicket"]), juce::String (R"({"status":"success","data":{"id":7},"error":null})"));
        }

        beginTest ("deferredMutationWaitsAndRejectsSecondRun");   // Review Focus 1
        {
            RecordingProvider tools;
            tools.names.add ("createTicket");
            Runtime rt (lib, {}, tools);
            std::vector<HostEvent> events;
            rt.onEvent = [&] (const HostEvent& e) { events.push_back (e); };
            load (rt, "007-mutation-run");
            rt.trigger ("Create", {}, actionOf (rt, 0));
            expectEquals ((int) tools.calls.size(), 1);
            expect (events.empty(), "the step after @Run waits for the answer");
            expectEquals (rt.querySnapshot()["newTicket"]["status"].toString(), juce::String ("loading"));

            rt.trigger ("Create", {}, actionOf (rt, 0));   // rejected while loading: its plan stops
            expectEquals ((int) tools.calls.size(), 1);
            expect (events.empty());

            if (! tools.pending.empty())
                tools.pending[0] (okResult (R"({"id": 7})"));

            expectEquals ((int) events.size(), 1, "only the first plan continues");
            expectEquals (rt.querySnapshot()["newTicket"]["status"].toString(), juce::String ("success"));

            rt.trigger ("Create", {}, actionOf (rt, 0));   // idle again: runs
            expectEquals ((int) tools.calls.size(), 2);
            if (tools.pending.size() > 1)
                tools.pending[1] ({ false, {}, "tool-error", "backend down" });

            expectEquals ((int) events.size(), 1, "a failed mutation stops the rest");

            const auto snap = rt.querySnapshot()["newTicket"];
            expectEquals (snap["status"].toString(), juce::String ("error"));
            expect (snap["error"].toString().contains ("backend down"), compact (snap));
            const auto errors = rt.toolErrors();
            expect (errors.size() == 1 && errors[0].code == "tool-error" && errors[0].source == "mutation");
        }

        beginTest ("a @Set value or mutation args that throw report runtime-error and stop the action");
        {
            RecordingProvider tools;
            tools.names.add ("createTicket");
            tools.answer = [] (const juce::String&, const juce::var&) { return okResult ("{}"); };
            bool fail = false;
            FunctionMap fns { { "Upper", [&] (const juce::Array<juce::var>& a) -> juce::var
                                {
                                    if (fail)
                                        throw std::runtime_error ("boom");
                                    return a[0].toString().toUpperCase();
                                } } };
            Runtime rt (lib, fns, tools);
            int events = 0;
            rt.onEvent = [&] (const HostEvent&) { ++events; };
            rt.push ("$x = \"a\"\nroot = Stack([set, run])\n"
                     "set = Button(\"Set\", Action([@Set($x, @Upper(\"b\")), @ToAssistant(\"after\")]))\n"
                     "m = Mutation(\"createTicket\", {title: @Upper($x)})\n"
                     "run = Button(\"Run\", Action([@Run(m), @ToAssistant(\"after\")]))\n");
            rt.end();
            fail = true;
            rt.trigger ("Set", {}, actionOf (rt, 0));
            expectEquals (rt.store().get ("$x").toString(), juce::String ("a"), "a failed value is not written");
            expectEquals (events, 0);
            expect (rt.actionErrors().size() == 1 && rt.actionErrors()[0].code == "runtime-error"
                    && rt.actionErrors()[0].source == "runtime");

            rt.trigger ("Run", {}, actionOf (rt, 1));
            expect (tools.calls.empty(), "args that failed to evaluate never reach the tool");
            expectEquals (events, 0);
            expect (rt.actionErrors().size() == 1 && rt.actionErrors()[0].code == "runtime-error");
        }

        beginTest ("@Each: each Button's @Set writes its own row's id");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push ("$sel = \"\"\nroot = Stack(rows)\n"
                     "rows = @Each(data, \"r\", Button(r.id, @Set($sel, r.id)))\n"
                     "data = [{id: \"a\"}, {id: \"b\"}, {id: \"c\"}]\n");
            rt.end();

            for (int i = 0; i < 3; ++i)
            {
                const auto id = juce::String::charToString ((juce::juce_wchar) ('a' + i));
                rt.trigger (id, {}, actionOf (rt, i));
                expectEquals (rt.store().get ("$sel").toString(), id);
            }
        }
    }

    void runFieldAndStreamTests (const Library& lib)
    {
        beginTest ("setFieldValue: page-level and named-form fields reach the event's formState");
        {
            RecordingProvider tools;
            std::vector<HostEvent> events;
            const auto record = [&] (const HostEvent& e) { events.push_back (e); };
            Runtime page (lib, {}, tools);
            page.onEvent = record;
            page.push (juce::File (OPENUI_FIXTURES_DIR).getChildFile ("state/004-form-page-level/input.oui").loadFileAsString());
            page.end();
            page.setFieldValue ({}, "note", "input", "rush");
            page.trigger ("Send", {}, actionOf (page, 1));
            expectEquals (compact (last (events).formState), juce::String (R"({"note":{"value":"rush","componentType":"input"}})"));

            Runtime form (lib, {}, tools);
            form.onEvent = record;
            form.push (juce::File (OPENUI_FIXTURES_DIR).getChildFile ("state/003-form-scope/input.oui").loadFileAsString());
            form.end();
            form.setFieldValue ("contact", "email", "input", "a@b.co");
            form.trigger ("Send", "contact", form.current().root["children"][0]["children"][1]["action"]);
            expectEquals (last (events).formName, juce::String ("contact"));
            expectEquals (compact (last (events).formState),
                          juce::String (R"({"contact":{"email":{"value":"a@b.co","componentType":"input"}}})"));
        }

        beginTest ("setFieldValue on a field bound to a $var writes the $var only; @Reset leaves no stale field");
        {
            RecordingProvider tools;
            std::vector<HostEvent> events;
            Runtime rt (lib, {}, tools);
            rt.onEvent = [&] (const HostEvent& e) { events.push_back (e); };
            rt.push ("$q = \"\"\nroot = Stack([search, send, clear])\n"
                     "search = Input(\"search\", \"Search\", $q)\n"
                     "send = Button(\"Send\", @ToAssistant(\"Send\"))\n"
                     "clear = Button(\"Clear\", Action([@Reset($q), @ToAssistant(\"Cleared\")]))\n");
            rt.end();
            rt.setFieldValue ({}, "search", "input", "late");
            expectEquals (rt.store().get ("$q").toString(), juce::String ("late"));
            rt.trigger ("Send", {}, actionOf (rt, 1));
            expectEquals (compact (last (events).formState), juce::String (R"({"$q":"late"})"));
            rt.trigger ("Clear", {}, actionOf (rt, 2));
            expectEquals (compact (last (events).formState), juce::String (R"({"$q":""})"));
        }

        beginTest ("clickDuringStream");   // Review Focus 4
        {
            const juce::String program = "$n = 0\nroot = Stack([go])\n"
                                         "go = Button(\"Go\", Action([@Set($n, 5), @Run(t), @ToAssistant(\"Hi\")]))\n"
                                         "t = Query(\"listTickets\", {n: $n}, {rows: []})\n";
            RecordingProvider tools;
            int events = 0;
            Runtime rt (lib, {}, tools);
            rt.onEvent = [&] (const HostEvent&) { ++events; };
            rt.push (program);                      // unfenced, still streaming
            rt.trigger ("Go", {}, actionOf (rt, 0));
            expectEquals ((int) rt.store().get ("$n"), 5, "an unfenced stream runs the action");
            expectEquals (events, 1);
            expect (tools.calls.empty(), "spec 4: the query waits for the end");
            rt.end();
            expectEquals ((int) tools.calls.size(), 1);
            expect (! tools.calls.empty() && sameJson (tools.calls[0].second, R"({"n":5})"));

            RecordingProvider framedTools;
            int framedEvents = 0;
            Runtime framed (lib, {}, framedTools);
            framed.onEvent = [&] (const HostEvent&) { ++framedEvents; };
            framed.push ("]]>openui:content\n" + program);   // a fenced response still open
            expect (framed.current().root.isObject(), "the fenced program renders while it streams");
            framed.trigger ("Go", {}, actionOf (framed, 0));
            expectEquals ((int) framed.store().get ("$n"), 0, "a click on an open fenced response does nothing");
            expectEquals (framedEvents, 0);
            framed.push ("]]>openui:end\n");        // the end line does not unblock: only the host's end() does
            framed.trigger ("Go", {}, actionOf (framed, 0));
            expectEquals ((int) framed.store().get ("$n"), 0, "still blocked after the end line, before end()");
            expectEquals (framedEvents, 0);
            framed.end();
            framed.trigger ("Go", {}, actionOf (framed, 0));
            expectEquals ((int) framed.store().get ("$n"), 5);
            expectEquals (framedEvents, 1);
        }

        beginTest ("clickDuringStream: @Run on a mutation while an unfenced stream is open stops the plan");
        {
            RecordingProvider tools;
            tools.names.add ("createTicket");
            tools.answer = [] (const juce::String&, const juce::var&) { return okResult (R"({"id": 7})"); };
            int events = 0;
            Runtime rt (lib, {}, tools);
            rt.onEvent = [&] (const HostEvent&) { ++events; };
            rt.push ("root = Stack([go])\nm = Mutation(\"createTicket\", {title: \"Bug\"})\n"
                     "go = Button(\"Go\", Action([@Run(m), @ToAssistant(\"x\")]))\n");
            rt.trigger ("Go", {}, actionOf (rt, 0));
            expect (tools.calls.empty(), "spec 4.6: no mutation while streaming");
            expectEquals (events, 0, "the plan stops, as the reference's fireMutation returns false");
            expect (rt.toolErrors().empty() && rt.actionErrors().empty(), "and no diagnostic");
            expectEquals (rt.querySnapshot()["m"]["status"].toString(), juce::String ("idle"));

            rt.end();
            rt.trigger ("Go", {}, actionOf (rt, 0));
            expectEquals ((int) tools.calls.size(), 1);
            expectEquals (events, 1);
        }
    }
};

static ActionRuntimeTests actionRuntimeTests;
