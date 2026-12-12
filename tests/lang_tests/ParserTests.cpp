#include <openui_juce/openui_juce.h>

using namespace openui::lang;

class ParserTests final : public juce::UnitTest
{
public:
    ParserTests() : juce::UnitTest ("Parser", "lang") {}

    /** The statement's value as an S-expression, or "<none>". */
    static juce::String tree (const juce::String& text)
    {
        auto s = parseStatement (text, true);
        return s && s->value != nullptr ? s->value->toDebugString() : juce::String ("<none>");
    }

    void runTest() override
    {
        beginTest ("precedence of every level of spec 1.5");
        expectEquals (tree ("x = 1 + 2 * 3 == 7 && !false || a"),
                      juce::String ("(|| (&& (== (+ 1 (* 2 3)) 7) (! false)) a)"));
        expectEquals (tree ("x = a > b == c < d"), juce::String ("(== (> a b) (< c d))"));
        expectEquals (tree ("x = 10 - 2 - 3"), juce::String ("(- (- 10 2) 3)"));
        expectEquals (tree ("x = 7 % 4 / 2"), juce::String ("(/ (% 7 4) 2)"));
        expectEquals (tree ("x = -a.b[0]"), juce::String ("(- ([] (. a b) 0))"));
        expectEquals (tree ("x = !!a"), juce::String ("(! (! a))"));
        expectEquals (tree ("x = (1 + 2) * 3"), juce::String ("(* (+ 1 2) 3)"));

        beginTest ("the ternary is right-associative and lowest");
        expectEquals (tree ("x = a || b ? c : d ? e : f"), juce::String ("(? (|| a b) c (? d e f))"));

        beginTest ("optional and trailing commas");
        expectEquals (tree ("x = Stack([a b, c,] \"col\",)"), juce::String ("(Stack [a b c] \"col\")"));

        beginTest ("object keys: names, strings, numbers, component names, $names; others are ?");
        expectEquals (tree ("x = {name: 1, \"q k\": 2, 2: 3, Card: 4, $s: 5, [: 6}"),
                      juce::String ("{name: 1, q k: 2, 2: 3, Card: 4, s: 5, ?: 6}"));

        beginTest ("indexing, digit fields, and m.0.1 reads the field 0.1");
        expectEquals (tree ("x = m[1][0]"), juce::String ("([] ([] m 1) 0)"));
        expectEquals (tree ("x = o.0"), juce::String ("(. o 0)"));
        expectEquals (tree ("x = m.0.1"), juce::String ("(. m 0.1)"));

        beginTest ("Count(x) is a reference: built-ins need @; Action works without @");
        expectEquals (tree ("x = Count(y)"), juce::String ("Count"));
        expectEquals (tree ("x = @Count(y)"), juce::String ("(@Count y)"));
        expectEquals (tree ("x = Action([@Run(q)])"), juce::String ("(Action [(@Run q)])"));
        expectEquals (tree ("x = @Action([])"), juce::String ("(@Action [])"));

        beginTest ("statement kinds");
        auto q = parseStatement ("x = Query(\"t\", {}, {rows: []})", true);
        expect (q.has_value() && q->kind == Statement::Kind::Query);
        auto m = parseStatement ("$x = Mutation(\"t\", {})", true);
        expect (m.has_value() && m->kind == Statement::Kind::Mutation && m->name == "$x");
        auto s = parseStatement ("$tab = \"a\"", true);
        expect (s.has_value() && s->kind == Statement::Kind::State);
        auto v = parseStatement ("Header = Text(\"a\")", true);
        expect (v.has_value() && v->kind == Statement::Kind::Value && v->name == "Header");

        beginTest ("binding assignment inside an expression");
        expectEquals (tree ("x = Input(\"q\", $q = \"a\")"), juce::String ("(Input \"q\" (= $q \"a\"))"));

        beginTest ("lines without name = expression are skipped");
        expect (! parseStatement ("Here is your page:", true).has_value());
        expect (! parseStatement ("a == b", true).has_value());
        expect (! parseStatement ("a = ", true).has_value());

        beginTest ("deepNestingDoesNotOverflow: past 256 levels the statement is dropped");
        expect (! parseStatement ("a = " + juce::String::repeatedString ("[", 100000), true).has_value());
        expect (parseStatement ("a = " + juce::String::repeatedString ("[", 200), true).has_value());

        beginTest ("implicit closing: brackets, strings, a trailing escape, a mismatched closer");
        auto open = parseStatement ("a = Stack([", true);
        expect (open.has_value() && open->neededImplicitClose);
        expectEquals (open->value->toDebugString(), juce::String ("(Stack [])"));
        expectEquals (closeImplicitly ("t = Text(\"a\\").text, juce::String ("t = Text(\"a\\\\\")"));
        expectEquals (closeImplicitly ("a = (1]").text, juce::String ("a = (1])"));
        expect (! closeImplicitly ("a = (1)").neededClose);
    }
};

static ParserTests parserTests;
