#include <openui_juce/openui_juce.h>
#include "../fixture_runner/Compare.h"

using namespace openui::lang;

class BuiltinTests final : public juce::UnitTest
{
public:
    BuiltinTests() : juce::UnitTest ("Builtins", "lang") {}

    static juce::String json (const juce::var& v)
    {
        return juce::JSON::toString (v, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none));
    }

    /** Equal under the fixture comparison rules (numbers by value). */
    void expectSame (const juce::var& actual, const juce::String& expectedJson)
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

        // `$v`'s default, with `extra` statements alongside.
        const auto valueOf = [&] (const juce::String& expression, const juce::String& extra = {})
        {
            StreamParser p;
            return evaluateText (p, "root = Stack([])\n" + extra + "\n$v = " + expression).state["$v"];
        };

        const auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };

        beginTest ("localeCompare: base letter, then accent, then case with lowercase first");
        expect (localeCompare ("a", "B") < 0);
        expect (localeCompare (u8 ("é"), "e") > 0);
        expect (localeCompare ("e", "f") < 0);
        expect (localeCompare ("b", "B") < 0);
        expect (localeCompare (u8 ("é"), "Z") < 0);
        expect (localeCompare ("abc", "abc") == 0);
        expect (localeCompare ("ab", "abc") < 0);
        expect (localeCompare (u8 ("Ž"), "z") > 0);

        beginTest ("@Sort: the five sorts of evaluation/008");
        const juce::String rows = "rows = [{n: 1, id: \"a\"}, {n: 3, id: \"b\"}, {n: 2, id: \"c\"}]";
        expectSame (valueOf (u8 ("@Sort([\"b\", \"B\", \"a\", \"é\", \"Z\"], \"\")")), u8 (R"(["a","b","B","é","Z"])"));
        expectSame (valueOf ("@Sort([\"10\", \"9\", \"100\"], \"\")"), R"(["9","10","100"])");
        expectSame (valueOf ("@Sort(rows, \"n\", \"desc\")", rows), R"([{"n":3,"id":"b"},{"n":2,"id":"c"},{"n":1,"id":"a"}])");
        expectSame (valueOf ("[@Sort(\"x\", \"\")]"), R"(["x"])");
        expectSame (valueOf ("@Sort([{k: \"b\"}, {k: null}, {k: \"a\"}], \"k\")"), R"([{"k":null},{"k":"a"},{"k":"b"}])");

        beginTest ("@Sort: stable, dot paths, desc only when exactly \"desc\"");
        expectSame (valueOf ("@Sort([{k: 1, i: 0}, {k: 0, i: 1}, {k: 1, i: 2}, {k: 0, i: 3}], \"k\")"),
                    R"([{"k":0,"i":1},{"k":0,"i":3},{"k":1,"i":0},{"k":1,"i":2}])");
        expectSame (valueOf ("@Sort([{a: {b: 2}}, {a: {b: 1}}], \"a.b\")"), R"([{"a":{"b":1}},{"a":{"b":2}}])");
        expectSame (valueOf ("@Sort([1, 3, 2], \"\", \"DESC\")"), R"([1,2,3])");
        expectSame (valueOf ("@Sort([1, 3, 2], \"\", \"desc\")"), R"([3,2,1])");

        beginTest ("@Each: the template per element; non-array gives []");
        expectSame (valueOf ("@Each([1, 2], \"x\", x * 10)"), R"([10,20])");
        expectSame (valueOf ("@Each(\"no\", \"x\", x)"), R"([])");

        beginTest ("@Each: the loop variable shadows a statement; a nested same name shadows the outer");
        expectSame (valueOf ("@Each([1, 2], \"x\", x * 10)", "x = 5"), R"([10,20])");
        expectSame (valueOf ("@Each([1, 2], \"x\", @Each([7], \"x\", x))"), R"([[7],[7]])");
        expectSame (valueOf ("@Each([1, 2], \"x\", @Each([3], \"y\", x + y))"), R"([[4],[5]])");
        expectSame (valueOf ("@Each([1], \"x\", y)", "x = 5\ny = x + 1"), R"([6])");

        beginTest ("@Each: a loop variable is not a reference (no unresolved, no errors)");
        StreamParser p1;
        const auto texts = evaluateText (p1, "root = Stack(@Each([\"a\", \"b\"], \"t\", Text(t)))");
        expectEquals (texts.unresolved.joinIntoString (","), juce::String());
        expect (texts.errors.empty(), json (toCanonical (texts)["errors"]));
        expectSame (toCanonical (texts)["root"]["props"]["children"],
                    R"([{"type":"Text","props":{"text":"a"}},{"type":"Text","props":{"text":"b"}}])");

        beginTest ("eachActionCapturesElement: each Set step keeps its own element");
        const juce::String program = "$sel = \"\"\nroot = Stack(rows)\n"
                                     "rows = @Each(data, \"r\", Button(r.id, Action([@Set($sel, r.id), @Set($sel, @Each([5], \"r\", r))])))\n";
        StreamParser p2;
        const auto first = evaluateText (p2, program + "data = [{id: \"a\"}, {id: \"b\"}]");
        p2.reset();
        StreamParser p3;
        const auto second = evaluateText (p3, program + "data = [{id: \"c\"}, {id: \"d\"}]");   // rows re-evaluated

        const auto checkCaptured = [&] (const Evaluated& e, const juce::StringArray& ids)
        {
            const auto* buttons = e.root["children"].getArray();
            expect (buttons != nullptr && buttons->size() == ids.size(), json (toCanonical (e)));

            if (buttons == nullptr || buttons->size() != ids.size())
                return;

            for (int i = 0; i < ids.size(); ++i)
            {
                const auto* action = asAction ((*buttons)[i]["action"]);
                expect (action != nullptr && action->steps.size() == 2, "button " + juce::String (i));

                if (action == nullptr || action->steps.size() != 2)
                    continue;

                const auto& step = action->steps.front();
                expectEquals (step.args[1].toString(), ids[i]);
                const auto* value = step.value.get();
                const bool captured = value != nullptr && value->kind == Node::Kind::Member && value->name == "id"
                                   && value->children[0]->kind == Node::Kind::Literal
                                   && value->children[0]->value["id"].toString() == ids[i];
                expect (captured, value != nullptr ? value->toDebugString() : juce::String ("no value"));

                const auto& inner = action->steps.back();   // the inner @Each rebinds r: left as a reference
                expectSame (inner.args[1], "[5]");
                expectEquals (inner.value != nullptr ? inner.value->toDebugString() : juce::String(), juce::String ("(@Each [5] \"r\" r)"));
            }
        };

        checkCaptured (first, { "a", "b" });
        checkCaptured (second, { "c", "d" });

        beginTest ("a long chain in a Set value inside @Each does not overflow the stack");
        juce::String chain;

        for (int i = 0; i < 100000; ++i)
            chain << " + 1";

        StreamParser p4;
        const auto deep = evaluateText (p4, "$x = 0\nroot = Stack(@Each([1], \"r\", Button(\"b\", @Set($x, r" + chain + "))))");
        expect (toCanonical (deep).isObject());

        beginTest ("@Round is JavaScript Math.round: a half rounds toward +infinity");
        expectSame (valueOf ("[@Round(-2.5)]"), "[-2]");
        expectSame (valueOf ("[@Round(2.5)]"), "[3]");
        expectSame (valueOf ("[@Round(0.49999999999999994)]"), "[0]");
        expectSame (valueOf ("@Round([1.005, -1.5], 1)"), R"([1,-1.5])");
    }
};

static BuiltinTests builtinTests;
