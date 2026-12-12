#include <openui_juce/openui_juce.h>

using namespace openui::lang;

class ProgramTests final : public juce::UnitTest
{
public:
    ProgramTests() : juce::UnitTest ("Program", "lang") {}

    Library library()
    {
        auto spec = juce::JSON::parse (R"json({
          "root": "Stack",
          "components": { "Input": { "signature": "Input(name: string, value?: $binding<string>)" } },
          "schema": {
            "properties": { "Stack": {}, "Card": {}, "Text": {}, "Input": {} },
            "$defs": {
              "Stack": { "properties": { "children": { "type": "array" }, "direction": { "type": "string" } }, "required": ["children"] },
              "Card":  { "properties": { "title": { "type": "string" }, "children": { "type": "array" } }, "required": ["title"] },
              "Text":  { "properties": { "text": { "type": "string" } }, "required": ["text"] },
              "Input": { "properties": { "name": { "type": "string" }, "value": { "type": "string" } }, "required": ["name"] }
            },
            "functions": { "Upper": { "params": { "properties": { "text": { "type": "string" } }, "required": ["text"] } } }
          }
        })json");
        auto lib = Library::fromJson (spec);
        expect (lib.has_value(), "library parses");
        return lib.value_or (Library{});
    }

    juce::var run (const juce::String& text)
    {
        StreamParser p;
        p.push (text);
        p.end();
        FunctionMap fns { { "Upper", [] (const juce::Array<juce::var>& a) { return juce::var (a[0].toString().toUpperCase()); } } };
        return toCanonical (evaluate (p.snapshot(), library(), fns));
    }

    static juce::String json (const juce::var& v)
    {
        return juce::JSON::toString (v, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none));
    }

    void runTest() override
    {
        beginTest ("emptyAndProseOnly: empty renders nothing quietly; prose is a fatal parse-failed");
        auto r = run ("");
        expect (r["root"].isVoid() && r["errors"].size() == 0, json (r));
        r = run ("Sorry, I can't do that.");
        expectEquals (json (r["errors"]), juce::String (R"([{"code":"parse-failed"}])"));
        expect (r["root"].isVoid());

        beginTest ("entry fallback renders with a non-fatal no-root");
        r = run ("page = Stack([Text(\"a\")])");
        expectEquals (json (r["root"]), juce::String (R"({"type":"Stack","props":{"children":[{"type":"Text","props":{"text":"a"}}]}})"));
        expectEquals (r["errors"][0]["code"].toString(), juce::String ("no-root"));

        beginTest ("root that is not a component: fatal no-root, nothing renders");
        r = run ("root = \"hello\"");
        expect (r["root"].isVoid());
        expectEquals (r["errors"][0]["code"].toString(), juce::String ("no-root"));

        beginTest ("a reference that closes a cycle is unresolved there");
        r = run ("root = Stack([a])\na = Card(\"A\", [b])\nb = Card(\"B\", [a])");
        expectEquals (json (r["unresolved"]), juce::String (R"(["a"])"));
        expectEquals (json (r["root"]["props"]["children"][0]["props"]["children"][0]["props"]["title"]), juce::String (R"("B")"));

        beginTest ("an unresolved reference is left out of an array");
        r = run ("root = Stack([t, missing])\nt = Text(\"x\")");
        expectEquals (r["root"]["props"]["children"].size(), 1);
        expectEquals (json (r["unresolved"]), juce::String (R"(["missing"])"));

        beginTest ("orphans, unknown components, excess args, missing required props");
        r = run ("root = Stack([Text(\"a\", \"extra\"), Bogus(1), Text()])\nold = Text(\"o\")");
        expectEquals (json (r["orphans"]), juce::String (R"(["old"])"));
        expectEquals (r["root"]["props"]["children"].size(), 1);
        juce::StringArray codes;

        for (const auto& e : *r["errors"].getArray())
            codes.add (e["code"].toString());

        codes.sort (false);
        expectEquals (codes.joinIntoString (","), juce::String ("excess-args,missing-required,unknown-component"));

        beginTest ("operators, state defaults, bindings and custom functions");
        r = run ("$n = 2\nroot = Stack([Text(\"a\" + 1.5 + null), Text(@Upper(\"x\")), Input(\"q\", $q), Text($n * 3 + \"\")])");
        expectEquals (json (r["root"]["props"]["children"]),
                      juce::String (R"([{"type":"Text","props":{"text":"a1.5"}},{"type":"Text","props":{"text":"X"}},)"
                                    R"({"type":"Input","props":{"name":"q","value":{"$binding":"$q"}}},{"type":"Text","props":{"text":"6"}}])"));
        expect (r["state"].hasProperty ("$n") && r["state"].hasProperty ("$q"), json (r["state"]));

        beginTest ("plucking a digit field from an array of arrays reads each element's index");
        r = run ("root = Stack([Text(\"\" + m.0 + \"|\" + m.length + \"|\" + o.0)])\nm = [[1, 2], [3, 4]]\no = {0: \"zero\"}");
        expectEquals (json (r["root"]["props"]["children"][0]["props"]["text"]), juce::String (R"("1,3|2|zero")"));

        beginTest ("an empty field name reads null (a half-typed o[\"k\"] streams as o[\"\"])");
        r = run ("root = Stack([Text(\"\" + o[\"\"] + @Count(@Filter(rows, \"a.\", \"==\", 1)))])\no = {k: \"v\"}\nrows = [{a: {b: 1}}]");
        expectEquals (json (r["root"]["props"]["children"][0]["props"]["text"]), juce::String (R"("0")"));

        beginTest ("query references read their defaults; built-ins count and filter");
        r = run ("root = Stack([Text(\"\" + @Count(@Filter(t.rows, \"s\", \"==\", \"open\")))])\n"
                 "t = Query(\"list\", {}, {rows: [{s: \"open\"}, {s: \"done\"}, {s: \"open\"}]})");
        expectEquals (json (r["root"]["props"]["children"][0]["props"]["text"]), juce::String (R"("2")"));
        expectEquals (r["orphans"].size(), 0);
    }
};

static ProgramTests programTests;

class ValuesTests final : public juce::UnitTest
{
public:
    ValuesTests() : juce::UnitTest ("Values", "lang") {}

    void runTest() override
    {
        beginTest ("toNumber never gives NaN");
        expectEquals (toNumber (juce::var (" 12 ")), 12.0);
        expectEquals (toNumber (juce::var ("abc")), 0.0);
        expectEquals (toNumber (juce::var ("0x1A")), 26.0);
        expectEquals (toNumber (juce::var (true)), 1.0);
        expectEquals (toNumber (juce::var ("+.5")), 0.5);
        expectEquals (toNumber (juce::var ("5.")), 5.0);
        expectEquals (toNumber (juce::var (".5e3")), 500.0);
        expectEquals (toNumber (juce::var ("-1.25E-2")), -0.0125);
        expect (std::isinf (toNumber (juce::var ("1e400"))));
        expectEquals (toNumber (juce::var ("1.2.3")), 0.0);
        expectEquals (toNumber (juce::var()), 0.0);

        beginTest ("loose equality");
        expect (looselyEquals (5.0, "5"));
        expect (looselyEquals (true, 1.0));
        expect (looselyEquals (juce::var(), juce::var()));
        expect (! looselyEquals (juce::var(), 0.0));
        expect (! looselyEquals ("abc", 0.0));

        beginTest ("truthiness");
        expect (! isTruthy ("") && isTruthy ("x") && ! isTruthy (0.0) && isTruthy (juce::Array<juce::var>()));

        beginTest ("Number::toString");
        expectEquals (jsNumberToString (0.1 + 0.2), juce::String ("0.30000000000000004"));
        expectEquals (jsNumberToString (1e21), juce::String ("1e+21"));
        expectEquals (jsNumberToString (123456789012.0), juce::String ("123456789012"));
        expectEquals (jsNumberToString (1e-7), juce::String ("1e-7"));
        expectEquals (jsNumberToString (-0.000001), juce::String ("-0.000001"));
        expectEquals (jsNumberToString (1.5), juce::String ("1.5"));
    }
};

static ValuesTests valuesTests;
