#include "RuntimeTestSupport.h"

#include <cmath>
#include <limits>
#include <type_traits>

using namespace openui::lang;
using namespace runtime_tests;

// The runtime against hostile hosts and model output: odd refresh intervals, write-back loops,
// destruction from a callback, stale or doubled tool answers, and patch calls out of order.
class RuntimeSafetyTests final : public juce::UnitTest
{
public:
    RuntimeSafetyTests() : juce::UnitTest ("Runtime safety", "lang") {}

    void runTest() override
    {
        const auto lib = Library::fromJson (juce::JSON::parse (juce::File (OPENUI_FIXTURES_DIR).getChildFile ("library.json")));
        expect (lib.has_value(), "the fixture library parses");
        runIntervalTests (*lib);
        runWriteBackTests (*lib);
        runAnswerTests (*lib);
        runPatchOrderTests (*lib);
        runDestructionTests (*lib);
    }

private:
    static juce::var actionOf (const Runtime& rt, int i)  { return rt.current().root["children"][i]["action"]; }

    static juce::String statusOf (const Runtime& rt, const char* statement)
    {
        return rt.querySnapshot()[juce::Identifier (statement)]["status"].toString();
    }

    void runIntervalTests (const Library& lib)
    {
        beginTest ("a 1e-12 refresh interval is floored at 0.05 s; a tick far ahead calls once, with no overflow");
        {
            RecordingProvider tools;
            tools.answer = [] (const juce::String&, const juce::var&) { return okResult ("{}"); };
            Runtime rt (lib, {}, tools);
            rt.push ("root = Stack([])\nt = Query(\"listTickets\", {}, {}, 1e-12)\n");
            rt.end();
            expectEquals ((int) tools.calls.size(), 1);
            rt.tick (0.0);   // arms
            rt.tick (0.01);
            expectEquals ((int) tools.calls.size(), 1, "0.01 s is under the floor");
            rt.tick (1.0e12);
            rt.tick (2.0e12);
            expectEquals ((int) tools.calls.size(), 3, "one call per tick, however many beats passed");
        }

        beginTest ("a NaN tick does nothing, and does not arm the interval");
        {
            RecordingProvider tools;
            tools.answer = [] (const juce::String&, const juce::var&) { return okResult ("{}"); };
            Runtime rt (lib, {}, tools);
            rt.push ("root = Stack([])\nt = Query(\"listTickets\", {}, {}, 1)\n");
            rt.end();
            rt.tick (std::nan (""));
            rt.tick (0.0);
            rt.tick (1.5);
            expectEquals ((int) tools.calls.size(), 2);
        }
    }

    void runWriteBackTests (const Library& lib)
    {
        beginTest ("an onChange that writes the current value back terminates");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push ("$n = 1\nroot = Stack([Input(\"n\", \"N\", $n)])\n");
            rt.end();
            int fires = 0;
            rt.onChange = [&] { if (++fires < 100) rt.setState ("$n", rt.store().get ("$n")); };
            rt.setState ("$n", 2);
            expectEquals (fires, 1, "the write-back changes nothing, so no second evaluation");

            fires = 0;
            rt.onChange = [&] { if (++fires < 100) rt.setFieldValue ({}, "n", "Input", rt.store().get ("$n")); };
            rt.setFieldValue ({}, "n", "Input", 3);
            expectEquals (fires, 1, "the bound field's write-back too");
            expectEquals ((int) rt.store().get ("$n"), 3);
        }

        beginTest ("an unchanged write still marks the key touched");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push ("$n = 1\nroot = Stack([])\n");
            rt.end();
            rt.setState ("$n", 1);
            rt.push ("$n = 5\nroot = Stack([])\n");
            rt.end();
            expectEquals ((int) rt.store().get ("$n"), 1, "a touched key keeps its value over a new default");
        }

        runNonFiniteWriteTests (lib);
    }

    /** JSON writes NaN and both infinities as null, so a JSON compare would call them all unchanged. */
    void runNonFiniteWriteTests (const Library& lib)
    {
        const auto inf = std::numeric_limits<double>::infinity();

        beginTest ("@Set from null to 1e999 is stored");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push ("$x = null\nroot = Stack([go])\ngo = Button(\"Go\", Action([@Set($x, 1e999)]))\n");
            rt.end();
            rt.trigger ("Go", {}, actionOf (rt, 0));
            const auto x = (double) rt.store().get ("$x");
            expect (std::isinf (x) && x > 0, rt.store().get ("$x").toString());
        }

        beginTest ("+Infinity replaced by -Infinity is stored, also inside an array or object");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push ("$x = null\n$y = null\nroot = Stack([])\n");
            rt.end();
            rt.setState ("$x", inf);
            rt.setState ("$x", -inf);
            expect ((double) rt.store().get ("$x") < 0, rt.store().get ("$x").toString());

            rt.setState ("$y", juce::Array<juce::var> { 1, inf });
            rt.setState ("$y", juce::Array<juce::var> { 1, -inf });
            expect ((double) rt.store().get ("$y")[1] < 0, "array element");

            auto* a = new juce::DynamicObject();
            a->setProperty ("v", inf);
            auto* b = new juce::DynamicObject();
            b->setProperty ("v", -inf);
            rt.setState ("$y", juce::var (a));
            rt.setState ("$y", juce::var (b));
            expect ((double) rt.store().get ("$y")["v"] < 0, "object property");
        }

        beginTest ("a host setState of NaN over null is stored; an onChange writing NaN back still terminates");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push ("$x = null\nroot = Stack([])\n");
            rt.end();
            int fires = 0;
            rt.onChange = [&] { if (++fires < 100) rt.setState ("$x", std::nan ("")); };
            rt.setState ("$x", std::nan (""));
            expect (std::isnan ((double) rt.store().get ("$x")), "$x is not NaN");   // fixed message: var(NaN).toString() is UB in JUCE (juce_String.cpp:2281)
            expectEquals (fires, 1, "NaN over NaN is unchanged");
        }
    }

    void runDestructionTests (const Library& lib)
    {
        beginTest ("an onEvent that destroys the runtime stops the plan");
        {
            RecordingProvider tools;
            auto rt = std::make_unique<Runtime> (lib, FunctionMap{}, tools);
            rt->push ("$n = 0\nroot = Stack([go])\n"
                      "go = Button(\"Go\", Action([@ToAssistant(\"a\"), @Set($n, 1), @ToAssistant(\"b\")]))\n");
            rt->end();
            int events = 0;
            rt->onEvent = [&] (const HostEvent&) { ++events; rt.reset(); };
            rt->trigger ("Go", {}, actionOf (*rt, 0));
            expect (rt == nullptr);
            expectEquals (events, 1);
        }

        beginTest ("an onChange that destroys the runtime with an answer still queued returns safely");
        {
            RecordingProvider tools;
            tools.answer = [] (const juce::String&, const juce::var&) { return okResult (R"({"rows": []})"); };
            auto rt = std::make_unique<Runtime> (lib, FunctionMap{}, tools);
            rt->push ("root = Stack([])\nt = Query(\"listTickets\", {}, {rows: []})\n");
            int changes = 0;
            rt->onChange = [&] { ++changes; rt.reset(); };   // the answer was posted inside `call`, behind this
            rt->end();
            expect (rt == nullptr);
            expectEquals (changes, 1);
            expectEquals ((int) tools.calls.size(), 1);
        }

        beginTest ("a synchronous mutation answer whose onChange destroys the runtime does not resume the plan");
        {
            RecordingProvider tools;
            tools.names.add ("createTicket");
            tools.answer = [] (const juce::String&, const juce::var&) { return okResult (R"({"id": 7})"); };
            auto rt = std::make_unique<Runtime> (lib, FunctionMap{}, tools);
            rt->push ("root = Stack([go])\nm = Mutation(\"createTicket\", {})\n"
                      "go = Button(\"Go\", Action([@Run(m), @ToAssistant(\"x\")]))\n");
            rt->end();
            int events = 0;
            rt->onEvent = [&] (const HostEvent&) { ++events; };
            rt->onChange = [&] { if (statusOf (*rt, "m") == "success") rt.reset(); };
            rt->trigger ("Go", {}, actionOf (*rt, 0));
            expect (rt == nullptr);
            expectEquals (events, 0);
        }
    }

    void runAnswerTests (const Library& lib)
    {
        const juce::String plan = "root = Stack([go])\nm = Mutation(\"createTicket\", {})\n"
                                  "go = Button(\"Go\", Action([@Run(m), @ToAssistant(\"x\")]))\n";

        beginTest ("Runtime is not copyable (a copy would share the liveness token and callbacks)");
        expect (! std::is_copy_constructible_v<Runtime> && ! std::is_copy_assignable_v<Runtime>);

        beginTest ("an answer for a mutation whose tool a patch changed is dropped; the old plan does not resume");
        {
            RecordingProvider tools;
            tools.names.addArray ({ "createTicket", "deleteTicket" });
            Runtime rt (lib, {}, tools);
            int events = 0;
            rt.onEvent = [&] (const HostEvent&) { ++events; };
            rt.push (plan);
            rt.end();
            rt.trigger ("Go", {}, actionOf (rt, 0));
            expectEquals ((int) tools.pending.size(), 1);
            rt.applyPatch ("m = Mutation(\"deleteTicket\", {})\n");
            tools.pending[0] (okResult (R"({"id": 7})"));
            expectEquals (statusOf (rt, "m"), juce::String ("idle"));
            expectEquals (events, 0);
        }

        beginTest ("a half-streamed tool name in a follow-up does not reset a mutation whose final tool is the same");
        {
            RecordingProvider tools;
            tools.names.add ("deleteTicket");
            tools.answer = [] (const juce::String&, const juce::var&) { return ToolResult { false, {}, "tool-error", "denied" }; };
            Runtime rt (lib, {}, tools);
            const juce::String rest = "leteTicket\", {})\ngo = Button(\"Go\", Action([@Run(m)]))\n";
            rt.push ("root = Stack([go])\nm = Mutation(\"de" + rest);
            rt.end();
            rt.trigger ("Go", {}, actionOf (rt, 0));
            expectEquals (statusOf (rt, "m"), juce::String ("error"));
            rt.push ("root = Stack([go])\nm = Mutation(\"de");   // a follow-up streams the same program
            rt.push (rest);
            rt.end();
            expectEquals (statusOf (rt, "m"), juce::String ("error"));
            expectEquals ((int) rt.toolErrors().size(), 1);
        }

        beginTest ("a provider that calls done twice: the second answer is ignored");
        {
            RecordingProvider tools;
            tools.names.add ("createTicket");
            Runtime rt (lib, {}, tools);
            int events = 0;
            rt.onEvent = [&] (const HostEvent&) { ++events; };
            rt.push (plan + "t = Query(\"listTickets\", {}, {rows: []})\n");
            rt.end();
            rt.trigger ("Go", {}, actionOf (rt, 0));
            expectEquals ((int) tools.pending.size(), 2);
            tools.pending[1] (okResult (R"({"id": 1})"));
            tools.pending[1] (okResult (R"({"id": 2})"));
            expectEquals (events, 1, "the rest of the plan runs once");
            tools.pending[0] (okResult (R"({"rows": [1]})"));
            tools.pending[0] (okResult (R"({"rows": [2]})"));
            expectEquals (compact (rt.querySnapshot()["t"]), juce::String (R"({"rows":[1]})"));
        }
    }

    void runPatchOrderTests (const Library& lib)
    {
        beginTest ("push() during a patch ends the patch first; the chunk starts a new program");
        {
            RecordingProvider tools;
            Runtime rt (lib, {}, tools);
            rt.push ("root = Stack([a])\na = Text(\"one\")\n");
            rt.end();
            rt.beginPatch();
            rt.pushPatch ("a = Text(\"two\")\n");
            rt.push ("root = Stack([])\n");
            expectEquals (rt.programText(), juce::String ("root = Stack([])\n"));
            rt.pushPatch ("b = Text(\"late\")\n");
            expectEquals (rt.programText(), juce::String ("root = Stack([])\n"), "the patch is over: pushPatch does nothing");
            rt.end();
            expect (rt.current().root.isObject());
        }

        beginTest ("beginPatch() before end() first ends the open stream");
        {
            RecordingProvider tools;
            tools.answer = [] (const juce::String&, const juce::var&) { return okResult (R"({"rows": []})"); };
            Runtime rt (lib, {}, tools);
            const juce::String program = "root = Stack([])\nt = Query(\"listTickets\", {}, {rows: []})\n";
            rt.push (program);
            rt.beginPatch();
            expectEquals ((int) tools.calls.size(), 1, "ended, so its query ran");
            rt.pushPatch ("root = Stack([Text(\"hi\")])\n");
            rt.endPatch();
            expectEquals (rt.programText(), mergeProgram (program, "root = Stack([Text(\"hi\")])\n"));
        }
    }
};

static RuntimeSafetyTests runtimeSafetyTests;
