#include "RuntimeTestSupport.h"

using namespace openui::lang;
using namespace runtime_tests;

// Milestone 2's deferred runtime gaps (docs/plans/m3-carry-forward.md), closed in Milestone 3.
class CarryForwardTests final : public juce::UnitTest
{
public:
    CarryForwardTests() : juce::UnitTest ("Carry-forward", "lang") {}

    void runTest() override
    {
        const auto lib = Library::fromJson (juce::JSON::parse (juce::File (OPENUI_FIXTURES_DIR).getChildFile ("library.json")));
        expect (lib.has_value(), "the fixture library parses");
        runStateTests (*lib);
        runValidationTests();
        runQueryTests (*lib);
    }

private:
    static juce::var actionOf (const Runtime& rt, int i)  { return rt.current().root["children"][i]["action"]; }

    void runStateTests (const Library& lib)
    {
        const juce::String boundForm = "$q = \"\"\nroot = Stack([Form(\"f\", [search, send, clear, set])])\n"
                                       "search = Input(\"search\", \"Search\", $q)\n"
                                       "send = Button(\"Send\", Action([@ToAssistant(\"Send\")]))\n"
                                       "clear = Button(\"Clear\", Action([@Reset($q), @ToAssistant(\"Cleared\")]))\n"
                                       "set = Button(\"Set\", Action([@Set($q, \"y\"), @ToAssistant(\"Set\")]))\n";

        beginTest ("resetBoundVarRefreshesFormState");
        {
            RecordingProvider tools;
            std::vector<HostEvent> events;
            Runtime rt (lib, {}, tools);
            rt.onEvent = [&] (const HostEvent& e) { events.push_back (e); };
            rt.push (boundForm);
            rt.end();
            const auto buttons = rt.current().root["children"][0]["children"];
            rt.setFieldValue ("f", "search", "input", "x");
            rt.trigger ("Send", "f", buttons[1]["action"]);
            expectEquals (compact (last (events).formState), juce::String (R"({"f":{"search":{"value":"x","componentType":"input"}}})"));
            rt.trigger ("Clear", "f", buttons[2]["action"]);
            expectEquals (rt.store().get ("$q").toString(), juce::String (""));
            expectEquals (compact (last (events).formState), juce::String (R"({"f":{"search":{"value":"","componentType":"input"}}})"));
            rt.setFieldValue ("f", "search", "input", "x");
            rt.trigger ("Send", {}, buttons[1]["action"]);
            expectEquals (compact (last (events).formState), juce::String (R"({"$q":"x"})"), "page level: the page vars, no extra field entry");
        }

        beginTest ("setBoundVarShowsInFormState");
        {
            RecordingProvider tools;
            std::vector<HostEvent> events;
            Runtime rt (lib, {}, tools);
            rt.onEvent = [&] (const HostEvent& e) { events.push_back (e); };
            rt.push (boundForm);
            rt.end();
            const auto buttons = rt.current().root["children"][0]["children"];
            rt.setFieldValue ("f", "search", "input", "x");
            rt.trigger ("Set", "f", buttons[3]["action"]);
            expectEquals (compact (last (events).formState), juce::String (R"({"f":{"search":{"value":"y","componentType":"input"}}})"));
        }

        beginTest ("failingSetValueReportsRuntimeError");
        {
            // The brief's `@NoSuch(1)` is not a failure in the spec: an unknown @name is null plus a
            // parser-side `unknown-function`, the statement kept (language.md 3.6). A host function
            // that throws is (spec 3.6: runtime-error, null).
            RecordingProvider tools;
            std::vector<HostEvent> events;
            const FunctionMap fns { { "Upper", [] (const juce::Array<juce::var>&) -> juce::var { throw std::runtime_error ("boom"); } } };
            Runtime rt (lib, fns, tools);
            rt.onEvent = [&] (const HostEvent& e) { events.push_back (e); };
            rt.push ("$a = 1\nroot = Stack([go])\n"
                     "go = Button(\"Go\", Action([@Set($a, @Upper(\"x\")), @Set($a, 7), @ToAssistant(\"after\")]))\n");
            rt.end();
            rt.trigger ("Go", {}, actionOf (rt, 0));
            const auto errors = rt.actionErrors();
            expectEquals ((int) errors.size(), 1);

            if (! errors.empty())
                expectEquals (errors[0].code, juce::String ("runtime-error"));

            expectEquals ((int) events.size(), 0, "the steps after the failed one did not run");
            expectEquals ((int) rt.store().get ("$a"), 1, "nothing was written");
        }

        beginTest ("unknownFunctionInSetWritesNullAndContinues");   // spec 3.6/8.2, fixture errors/002
        {
            RecordingProvider tools;
            std::vector<HostEvent> events;
            Runtime rt (lib, {}, tools);
            rt.onEvent = [&] (const HostEvent& e) { events.push_back (e); };
            rt.push ("$a = 1\nroot = Stack([go])\ngo = Button(\"Go\", Action([@Set($a, @NoSuch(1)), @ToAssistant(\"after\")]))\n");
            rt.end();
            rt.trigger ("Go", {}, actionOf (rt, 0));
            expectEquals ((int) rt.actionErrors().size(), 0);
            expect (rt.store().get ("$a").isVoid() || rt.store().get ("$a") == juce::var(), "null written");
            expectEquals ((int) events.size(), 1, "the next step ran");
        }
    }

    void runValidationTests()
    {
        beginTest ("patternOver512CharsFails");
        {
            const auto rulesOf = [] (const juce::String& pattern)
            {
                auto* o = new juce::DynamicObject();
                o->setProperty ("pattern", pattern);
                return juce::var (o);
            };

            const auto at512 = juce::String::repeatedString ("a", 512), at513 = juce::String::repeatedString ("a", 513);
            expect (! firstFailingRule (at512, rulesOf (at512)).has_value(), "512 compiles and matches");
            expect (firstFailingRule ("b", rulesOf (at512)).has_value(), "512 compiles and does not match");
            const auto failing = firstFailingRule (at513, rulesOf (at513));
            expect (failing.has_value() && *failing == "pattern", "513 characters: the rule fails, though the text would match");
        }

        beginTest ("nestedQuantifierPatternIsRejectedWithoutHanging");
        {
            const auto rulesOf = [] (const juce::String& pattern)
            {
                auto* o = new juce::DynamicObject();
                o->setProperty ("pattern", pattern);
                return juce::var (o);
            };

            const juce::String attack ("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa!");
            const juce::String bad[] = { "(a+)+$", "(a*)*$", "(a+)*$", "(a{1,})+$", "(a|a)+$", "((a+)b?)+$", "(?:a+)+$", "(.*a)+$", "(\\w+\\w)+$", "(a+a)+$", "(x{2,})+$", "(a|ab)+$" };

            for (const auto& pattern : bad)
            {
                const auto start = juce::Time::getMillisecondCounterHiRes();
                const auto failing = firstFailingRule (attack, rulesOf (pattern));
                const auto took = juce::Time::getMillisecondCounterHiRes() - start;
                expect (took < 200.0, pattern + " returned promptly (" + juce::String (took) + " ms)");
                expect (failing.has_value() && *failing == "pattern", pattern + " is rejected like an over-long pattern");
            }

            // A rejected pattern must fail even on a text it would match if it were run: this tells rejection apart from
            // a plain non-match (the attack text above does not match most of these anyway).
            const struct { const char* pattern; const char* text; } alsoBad[] = {
                { "(a+)+$", "aaa" }, { "(a*)*$", "aaa" }, { "(a+)*$", "aaa" }, { "(a{1,})+$", "aaa" }, { "(a|a)+$", "aaa" },
                { "((a+)b?)+$", "aab" }, { "(?:a+)+$", "aa" }, { "(.*a)+$", "aa" }, { R"((\w+\w)+$)", "ab" }, { "(a+a)+$", "aa" },
                { "(x{2,})+$", "xx" }, { "(a|ab)+$", "ab" },
                // Round 3: two quantified atoms in one iteration, or a bounded one that can match the separator.
                { R"(^(a+a+-)+$)", "aa-" }, { R"(^(-a+a+)*$)", "-aa" }, { R"(^(-a{1,2}a*)*$)", "-aa" }, { R"(^(-a*-?)*$)", "-a-" },
                { R"(^(\.a*\.?)*$)", ".a." }, { R"(^([a-z]+[a-z0-9]*\.)+$)", "ab." }, { R"((x+y+\.)+)", "xy." }, { R"((a+-?)+)", "a-" } };

            for (const auto& b : alsoBad)
            {
                const auto failing = firstFailingRule (b.text, rulesOf (b.pattern));
                expect (failing.has_value() && *failing == "pattern", juce::String (b.pattern) + " is rejected even on a matching text");
            }

            const struct { const char* pattern; const char* text; bool matches; } good[] = {
                { "^[a-z]+$", "abc", true }, { "^[a-z]+$", "ABC", false },
                { R"(^\d{3}-\d{4}$)", "555-1234", true }, { "^(ab)+$", "abab", true },
                { "[+*]+", "+*+", true }, { R"(\(a+\)+)", "(aaa)", true }, { "^(ab)+$", "aba", false },
                // Fix round 2: an unambiguous group (a separator its inner quantified atom cannot match) is not flagged.
                { R"re(^[a-z]+(\.[a-z]+)*$)re", "ab.cd.ef", true }, { R"re(^[a-z]+(\.[a-z]+)*$)re", "ab..cd", false },
                { R"re(^[a-z]+(-[a-z]+)*$)re", "my-slug-x", true }, { R"re(^\w+(\.\w+)*$)re", "a_1.b2", true },
                { R"re(^([a-z0-9]+-)*[a-z0-9]+$)re", "ab-12-cd", true }, { R"re(^([a-z0-9]+-)*[a-z0-9]+$)re", "ab--cd", false },
                { R"re(^[\w.-]+@([\w-]+\.)+[\w-]{2,4}$)re", "a.b@mail-x.example.com", true },
                { R"re(^[\w.-]+@([\w-]+\.)+[\w-]{2,4}$)re", "a.b@nodot", false },
                { R"re((\d+,)+)re", "1,22,", true }, { R"re(^([^.]+\.)+$)re", "ab.cd.", true } };

            for (const auto& g : good)
            {
                const auto failing = firstFailingRule (g.text, rulesOf (g.pattern));
                expect (failing.has_value() == ! g.matches, juce::String (g.pattern) + " on " + g.text + " behaves as before");
            }
        }
    }

    void runQueryTests (const Library& lib)
    {
        beginTest ("deletedQueryIsPruned");
        {
            RecordingProvider tools;
            tools.answer = [] (const juce::String&, const juce::var&) { return okResult (R"({"rows": [1]})"); };
            Runtime rt (lib, {}, tools);
            const juce::String program = "root = Stack([Text(\"hi\")])\nq = Query(\"listTickets\", {}, {rows: []})\n";
            rt.push (program);
            rt.end();
            expectEquals ((int) tools.calls.size(), 1);
            rt.applyPatch ("q = null\n");
            expect (! rt.programText().contains ("Query"), "the patch deleted q");
            expectEquals ((int) tools.calls.size(), 1);
            rt.applyPatch ("q = Query(\"listTickets\", {}, {rows: []})\n");
            expectEquals ((int) tools.calls.size(), 2, "q is fetched again, not served from the stale cache");
        }

        beginTest ("lateAnswerForPrunedQueryIsDropped");
        {
            RecordingProvider tools;   // answers are held in `pending`
            Runtime rt (lib, {}, tools);
            const juce::String q = "q = Query(\"listTickets\", {n: 1}, {rows: []})\n";
            rt.push ("root = Stack([Text(\"hi\")])\n" + q);
            rt.end();                       // call 0, held
            rt.applyPatch ("q = null\n");
            rt.applyPatch (q);              // re-added: fetched again, call 1, held
            expectEquals ((int) tools.calls.size(), 2);
            tools.pending[0] (okResult (R"({"rows": ["old"]})"));
            expect (rt.querySnapshot()["q"]["rows"].size() == 0, "the old answer is dropped");
            tools.pending[1] (okResult (R"({"rows": ["new"]})"));
            expectEquals (rt.querySnapshot()["q"]["rows"][0].toString(), juce::String ("new"));
        }

        beginTest ("lateAnswerForPrunedMutationIsDropped");
        {
            const juce::String m = "m = Mutation(\"first\", {})\n";
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push ("root = Stack([go])\ngo = Button(\"Go\", Action([@Run(m), @ToAssistant(\"after\")]))\n" + m);
            rt.end();
            int events = 0;
            rt.onEvent = [&] (const HostEvent&) { ++events; };
            rt.trigger ("Go", {}, actionOf (rt, 0));   // call 0, held
            rt.applyPatch ("m = null\n");
            tools.pending[0] (okResult ("{}"));
            expectEquals (events, 0, "no onSuccess for a pruned mutation");
            expect (rt.querySnapshot()["m"].isVoid(), "no ghost mutation state");
            rt.applyPatch (m);              // re-added: idle, not the old answer's result
            expectEquals (rt.querySnapshot()["m"]["status"].toString(), juce::String ("idle"));
        }

        beginTest ("runQueryDuringStreamRunsAfterEnd");
        {
            const juce::String program = "root = Stack([go])\ngo = Button(\"Go\", Action([@Run(q)]))\n"
                                         "q = Query(\"listTickets\", {}, {rows: []})\n";
            RecordingProvider tools;
            tools.answer = [] (const juce::String&, const juce::var&) { return okResult (R"({"rows": []})"); };
            Runtime rt (lib, {}, tools);
            rt.push (program);
            rt.end();
            expectEquals ((int) tools.calls.size(), 1);
            rt.push (program);   // a second response streams: q's args are unchanged, so it would not run again
            rt.trigger ("Go", {}, actionOf (rt, 0));   // unfenced, still streaming
            expectEquals ((int) tools.calls.size(), 1, "nothing runs while streaming");
            rt.end();
            expectEquals ((int) tools.calls.size(), 2, "fetched once, right after end()");
        }

        beginTest ("answerDuringStreamDoesNotStartHeldRefetch");
        {
            const juce::String program = "root = Stack([Text(\"hi\")])\nq = Query(\"listTickets\", {}, {rows: []})\n";
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push (program);
            rt.end();
            rt.refetch ("q");   // in flight: held
            rt.push (program);  // a new response streams
            tools.pending[0] (okResult (R"({"rows": [1]})"));
            expectEquals ((int) tools.calls.size(), 1, "no call while streaming");
            rt.end();
            expectEquals ((int) tools.calls.size(), 2, "the held refetch runs after end()");
        }
    }
};

static CarryForwardTests carryForwardTests;
