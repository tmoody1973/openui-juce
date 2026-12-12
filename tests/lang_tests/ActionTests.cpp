#include <openui_juce/openui_juce.h>
#include "../fixture_runner/Compare.h"

using namespace openui::lang;

class ActionTests final : public juce::UnitTest
{
public:
    ActionTests() : juce::UnitTest ("Actions", "lang") {}

    static juce::String json (const juce::var& v)
    {
        return juce::JSON::toString (v, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none));
    }

    /** Equal under the fixture comparison rules (numbers by value). */
    void expectSame (const juce::var& actual, const char* expectedJson)
    {
        auto wrap = [] (const juce::var& v) { auto* o = new juce::DynamicObject(); o->setProperty ("v", v); return juce::var (o); };
        const auto result = openui::fixtures::compareCanonical (wrap (actual), wrap (juce::JSON::parse (expectedJson)));
        expect (result.pass, result.why + " in " + json (actual));
    }

    void runTest() override
    {
        const auto lib = Library::fromJson (juce::JSON::parse (juce::File (OPENUI_FIXTURES_DIR).getChildFile ("library.json")));
        expect (lib.has_value(), "the fixture library parses");

        const auto evaluateText = [&] (StreamParser& p, const juce::String& text)
        {
            p.push (text);
            p.end();
            return evaluate (p.snapshot(), *lib, {});
        };

        const auto firstAction = [] (const Evaluated& e) { return e.root["children"][0]["action"]; };

        beginTest ("Action([...]) summarizes as one value with its steps in order (actions/001)");
        StreamParser p1;
        const auto several = evaluateText (p1, "$n = 1\n$m = 7\nroot = Stack([go])\n"
                                               "go = Button(\"Go\", Action([@Set($n, 5), @Reset($m), @ToAssistant(\"done\")]))");
        expectSame (summarize (firstAction (several)),
                    R"({"actions":[{"action":"Set","args":["$n",5]},{"action":"Reset","args":["$m"]},{"action":"ToAssistant","args":["done"]}]})");
        expect (several.errors.empty());

        beginTest ("a plain list of actions is a list of one-step values, not an error (actions/011)");
        StreamParser p2;
        const auto list = evaluateText (p2, "$saved = false\nroot = Stack([save])\nsave = Button(\"Save\", [@Set($saved, true), @ToAssistant(\"Saved\")])");
        expectSame (summarize (firstAction (list)),
                    R"([{"actions":[{"action":"Set","args":["$saved",true]}]},{"actions":[{"action":"ToAssistant","args":["Saved"]}]}])");
        expect (list.errors.empty(), json (toCanonical (list)["errors"]));
        expect (asAction (firstAction (list)) == nullptr, "a list is not an ActionValue");

        beginTest ("Node::clone() is a deep copy");
        StreamParser p3;
        p3.push ("x = Stack([Text(\"a\" + $b, {k: [1, -2]}), @Count(y.z[0])], $c ? 1 : 2)");
        p3.end();
        const auto* original = p3.snapshot().statements.front()->value.get();
        const auto copy = original->clone();
        expectEquals (copy->toDebugString(), original->toDebugString());
        expect (copy.get() != original && copy->children.front().get() != original->children.front().get());

        beginTest ("a Set step's value outlives the parser");
        StreamParser p4;
        const auto set = evaluateText (p4, "$n = 1\nroot = Stack([Button(\"Up\", @Set($n, $n + 1))])");
        const auto* action = asAction (firstAction (set));
        expect (action != nullptr && action->steps.size() == 1);

        if (action != nullptr && ! action->steps.empty())
        {
            const auto& step = action->steps.front();
            expectEquals (step.targets.joinIntoString (","), juce::String ("$n"));
            expectSame (juce::var (step.args), R"(["$n",2])");
            p4.reset();
            expect (step.value != nullptr);
            expectEquals (step.value != nullptr ? step.value->toDebugString() : juce::String(), juce::String ("(+ $n 1)"));
        }

        beginTest ("actions serialize back to action calls (spec 9.2)");
        StreamParser p5;
        const auto program = evaluateText (p5, "$n = 1\nroot = Stack([a, b, c])\n"
                                               "a = Button(\"A\", Action([@Set($n, 5), @Reset($n), @ToAssistant(\"x\", {k: 0})]))\n"
                                               "b = Button(\"B\", @OpenUrl(\"https://openui.com\"), null, @CopyToClipboard(\"t\"))\n"
                                               "c = Button(\"C\", [@Run(save), @ToAssistant(\"y\")])\n"
                                               "save = Mutation(\"saveIt\", {})");
        const auto text = serializeProgram (program, *lib);
        StreamParser p6;
        const auto again = evaluateText (p6, text);
        expectEquals (json (toCanonical (again)["root"]), json (toCanonical (program)["root"]), text);
        expect (text.contains ("Action([@Set($n, 5), @Reset($n), @ToAssistant(\"x\", {k: 0})])"), text);
        expect (text.contains ("@OpenUrl(\"https://openui.com\"), null, @CopyToClipboard(\"t\"))"), text);
        expect (text.contains ("[@Run(save), @ToAssistant(\"y\")]"), text);
    }
};

static ActionTests actionTests;
