#include <openui_juce/openui_juce.h>

#include <stdexcept>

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
        return runWith (library(), text);
    }

    juce::var runWith (const Library& lib, const juce::String& text, bool ended = true)
    {
        StreamParser p;
        p.push (text);

        if (ended)
            p.end();

        FunctionMap fns { { "Upper", [] (const juce::Array<juce::var>& a) { return juce::var (a[0].toString().toUpperCase()); } } };
        return toCanonical (evaluate (p.snapshot(), lib, fns));
    }

    /** The conformance library: Tag.color is an enum, Card.children a list of components. */
    Library fixtureLibrary()
    {
        auto lib = Library::fromJson (juce::JSON::parse (juce::File (OPENUI_FIXTURES_DIR).getChildFile ("library.json")));
        expect (lib.has_value(), "fixture library parses");
        return lib.value_or (Library{});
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

        const auto fixtures = fixtureLibrary();

        beginTest ("an enum misfit is left out with one type-mismatch on its statement");
        r = runWith (fixtures, "root = Stack([t])\nt = Tag(\"x\", \"purple\")");
        expectEquals (json (r["root"]["props"]["children"][0]), juce::String (R"({"type":"Tag","props":{"text":"x"}})"));
        expectEquals (json (r["errors"]), juce::String (R"([{"code":"type-mismatch","statementId":"t"}])"));
        expectEquals (json (r["errorObjects"]),
                      juce::String (R"([{"source":"parser","code":"type-mismatch","statementId":"t","component":"Tag","path":"/color"}])"));

        beginTest ("a value read from state is not type-checked");
        r = runWith (fixtures, "$v = \"purple\"\nroot = Stack([t])\nt = Tag(\"x\", $v)");
        expectEquals (json (r["root"]["props"]["children"][0]["props"]["color"]), juce::String (R"("purple")"));
        expectEquals (r["errors"].size(), 0, json (r["errors"]));

        beginTest ("enum checks wait for the stream to end");
        r = runWith (fixtures, "root = Stack([t])\nt = Tag(\"x\", \"purple\")\n", false);
        expectEquals (json (r["root"]["props"]["children"][0]["props"]["color"]), juce::String (R"("purple")"));
        expectEquals (r["errors"].size(), 0, json (r["errors"]));

        beginTest ("a list prop given a bare value is a type-mismatch and left out");
        r = runWith (fixtures, "root = Stack([card])\ncard = Card(\"T\", Text(\"a\"))");
        expectEquals (json (r["root"]["props"]["children"][0]), juce::String (R"({"type":"Card","props":{"title":"T"}})"));
        expectEquals (json (r["errorObjects"][0]["path"]), juce::String (R"("/children")"));

        beginTest ("data in a component-only slot is left out, one error per item at its index");
        r = runWith (fixtures, "root = Stack([Text(\"a\"), \"plain\", null, {title: \"x\"}])");
        expectEquals (json (r["root"]["props"]["children"]), juce::String (R"([{"type":"Text","props":{"text":"a"}},null])"));
        expectEquals (json (r["errorObjects"]),
                      juce::String (R"([{"source":"parser","code":"type-mismatch","statementId":"root","component":"Stack","path":"/children/1"},)"
                                    R"({"source":"parser","code":"type-mismatch","statementId":"root","component":"Stack","path":"/children/3"}])"));

        beginTest ("a plain list of actions in an action slot is data, not an error (spec 6.3)");
        r = runWith (fixtures, "root = Stack([Button(\"Go\", [@ToAssistant(\"a\"), @OpenUrl(\"u\")])])");
        expectEquals (r["root"]["props"]["children"][0]["props"]["action"].size(), 2);
        expectEquals (r["errors"].size(), 0, json (r["errors"]));

        beginTest ("data in an action slot is a type-mismatch; a required misfit drops the component");
        r = runWith (fixtures, "root = Stack([Button(\"Go\", \"go\"), Metric(\"m\", \"many\")])");
        expectEquals (json (r["root"]["props"]["children"]), juce::String (R"([{"type":"Button","props":{"label":"Go"}}])"));
        expectEquals (r["errors"].size(), 2, json (r["errors"]));

        beginTest ("the kind of a written object is fixed whatever its fields read: data in a component slot");
        r = runWith (fixtures, "$x = \"t\"\nroot = Stack([Text(\"a\"), {title: $x}])");
        expectEquals (json (r["root"]["props"]["children"]), juce::String (R"([{"type":"Text","props":{"text":"a"}}])"));
        expectEquals (json (r["errorObjects"]),
                      juce::String (R"([{"source":"parser","code":"type-mismatch","statementId":"root","component":"Stack","path":"/children/1"}])"));

        beginTest ("a written component in an action slot is a type-mismatch whatever its args read");
        r = runWith (fixtures, "$x = \"t\"\nroot = Stack([Button(\"Go\", Text($x))])");
        expectEquals (json (r["root"]["props"]["children"]), juce::String (R"([{"type":"Button","props":{"label":"Go"}}])"));
        expectEquals (json (r["errorObjects"]),
                      juce::String (R"([{"source":"parser","code":"type-mismatch","statementId":"root","component":"Button","path":"/action"}])"));

        beginTest ("a component whose args read state still renders in a component slot");
        r = runWith (fixtures, "$x = \"t\"\nroot = Stack([Text($x)])");
        expectEquals (json (r["root"]["props"]["children"]), juce::String (R"([{"type":"Text","props":{"text":"t"}}])"));
        expectEquals (r["errors"].size(), 0, json (r["errors"]));

        beginTest ("errors/005: a missing required prop carries the error object fields");
        r = runWith (fixtures, "root = Stack([Text(\"a\"), chart])\nchart = Metric(\"Revenue\")");
        expectEquals (json (r["errorObjects"]),
                      juce::String (R"([{"source":"parser","code":"missing-required","statementId":"chart","component":"Metric","path":"/value"}])"));

        functionArguments (fixtures);
        actionArguments (fixtures);
        liveState (fixtures);
    }

    static Evaluated evaluateWith (const Library& lib, const juce::String& text, const FunctionMap& fns, bool ended = true)
    {
        StreamParser p;
        p.push (text);

        if (ended)
            p.end();

        return evaluate (p.snapshot(), lib, fns);
    }

    /** Echo(text = "d", n?: number) joins its arguments with "|", Boom() throws, Num() returns a string against `returns: number`,
        Pick() returns an object whose `size` its `returns` defaults to "md", and the action Notify(text, level = "info"). */
    Library argumentLibrary()
    {
        auto lib = Library::fromJson (juce::JSON::parse (R"json({
          "root": "Stack",
          "schema": {
            "properties": { "Stack": {}, "Text": {}, "Button": {} },
            "$defs": {
              "Stack":  { "properties": { "children": { "type": "array" } }, "required": ["children"] },
              "Text":   { "properties": { "text": { "type": "string" } }, "required": ["text"] },
              "Button": { "properties": { "label": { "type": "string" }, "action": {} }, "required": ["label"] }
            },
            "functions": {
              "Echo": { "params": { "properties": { "text": { "type": "string", "default": "d" }, "n": { "type": "number" } }, "required": ["text"] } },
              "Boom": { "params": { "properties": {} } },
              "Num":  { "params": { "properties": {} }, "returns": { "type": "number" } },
              "Pick": { "params": { "properties": {} },
                        "returns": { "type": "object", "properties": { "label": { "type": "string" }, "size": { "type": "string", "default": "md" } } } }
            },
            "actions": {
              "Notify": { "params": { "properties": { "text": { "type": "string" }, "level": { "type": "string", "default": "info" } }, "required": ["text"] } }
            }
          }
        })json"));
        expect (lib.has_value(), "argument library parses");
        return lib.value_or (Library{});
    }

    /** Spec 3.6, fixtures errors/014 and evaluation/011 in miniature. */
    void functionArguments (const Library& fixtures)
    {
        int upperCalls = 0;
        const FunctionMap upper { { "Upper", [&upperCalls] (const juce::Array<juce::var>& a)
                                    { ++upperCalls; return juce::var (toJsString (a[0]).toUpperCase()); } } };
        const auto placeholder = [] (const juce::var& r) { return r["root"]["props"]["children"][0]["props"]["placeholder"]; };

        beginTest ("functions: an extra argument is dropped with excess-args, the call runs");
        auto r = toCanonical (evaluateWith (fixtures, "root = Stack([a])\na = Input(\"a\", @Upper(\"x\", \"y\"))", upper));
        expectEquals (json (placeholder (r)), juce::String (R"("X")"));
        expectEquals (json (r["errors"]), juce::String (R"([{"code":"excess-args","statementId":"a"}])"));

        beginTest ("functions: a literal misfit is a type-mismatch and the call is null, never run");
        upperCalls = 0;
        r = toCanonical (evaluateWith (fixtures, "root = Stack([b])\nb = Input(\"b\", @Upper(3))", upper));
        expect (placeholder (r).isVoid(), json (r["root"]));
        expectEquals (json (r["errorObjects"]),
                      juce::String (R"([{"source":"parser","code":"type-mismatch","statementId":"b","component":"Upper","path":"/text"}])"));
        expectEquals (upperCalls, 0);

        beginTest ("functions: a missing or literal null required argument is reported, the call is null");
        r = toCanonical (evaluateWith (fixtures, "root = Stack([c, d])\nc = Input(\"c\", @Upper())\nd = Input(\"d\", @Upper(null))", upper));
        expectEquals (json (r["errors"]), juce::String (R"([{"code":"missing-required","statementId":"c"},{"code":"null-required","statementId":"d"}])"));
        expectEquals (upperCalls, 0);

        beginTest ("functions: a required argument null at run time makes the call null with no error");
        r = toCanonical (evaluateWith (fixtures, "root = Stack([a, b, t])\na = Input(\"a\", @Upper($unset))\nb = Input(\"b\", @Upper(missing))\n"
                                                 "t = Text(@Upper($unset) == null ? \"null\" : \"other\")", upper));
        expect (placeholder (r).isVoid(), json (r["root"]));
        expectEquals (json (r["root"]["props"]["children"][2]["props"]["text"]), juce::String (R"("null")"));
        expectEquals (r["errors"].size(), 0, json (r["errors"]));
        expectEquals (upperCalls, 0);

        beginTest ("functions: a misfit known only at run time reports runtime-error, the call is null");
        r = toCanonical (evaluateWith (fixtures, "$n = 3\nroot = Stack([e])\ne = Input(\"e\", @Upper($n))", upper));
        expect (placeholder (r).isVoid(), json (r["root"]));
        expectEquals (json (r["errorObjects"]),
                      juce::String (R"([{"source":"runtime","code":"runtime-error","statementId":"e","component":"Upper","path":"/text"}])"));

        beginTest ("functions: while streaming an invalid call is null and its error waits for the end");
        r = toCanonical (evaluateWith (fixtures, "root = Stack([b])\nb = Input(\"b\", @Upper(3))\n", upper, false));
        expect (placeholder (r).isVoid(), json (r["root"]));
        expectEquals (r["errors"].size(), 0, json (r["errors"]));

        const auto lib = argumentLibrary();
        const FunctionMap fns {
            { "Echo", [] (const juce::Array<juce::var>& a)
                      {
                          juce::StringArray parts;

                          for (const auto& v : a)
                              parts.add (toJsString (v));

                          return juce::var (parts.joinIntoString ("|"));
                      } },
            { "Boom", [] (const juce::Array<juce::var>&) -> juce::var { throw std::runtime_error ("boom"); } },
            { "Num",  [] (const juce::Array<juce::var>&) { return juce::var ("not a number"); } },
            { "Pick", [] (const juce::Array<juce::var>&)
                      {
                          auto* o = new juce::DynamicObject();
                          o->setProperty ("label", "x");
                          o->setProperty ("size", 3);   // a misfit, which `returns` repairs to its default
                          return juce::var (o);
                      } } };
        const auto texts = [] (const Evaluated& e)
        {
            juce::StringArray out;

            const auto children = toCanonical (e)["root"]["props"]["children"];

            if (children.isArray())
                for (const auto& child : *children.getArray())
                    out.add (json (child["props"]["text"]));

            return out.joinIntoString (" ");
        };

        beginTest ("functions: defaults fill missing and invalid arguments; an invalid optional one is left out");
        auto e = evaluateWith (lib, "root = Stack([Text(@Echo()), Text(@Echo(5)), Text(@Echo(\"x\", \"bad\")), Text(@Echo(\"x\", 2))])", fns);
        expectEquals (texts (e), juce::String (R"("d" "d" "x" "x|2")"));
        expectEquals (json (toCanonical (e)["errorObjects"]),
                      juce::String (R"([{"source":"parser","code":"type-mismatch","statementId":"root","component":"Echo","path":"/text"},)"
                                    R"({"source":"parser","code":"type-mismatch","statementId":"root","component":"Echo","path":"/n"}])"));

        beginTest ("functions: a throw or a result that misfits `returns` is a runtime-error and null");
        e = evaluateWith (lib, "root = Stack([Text(@Boom() == null ? \"null\" : \"x\"), Text(@Num() == null ? \"null\" : \"x\")])", fns);
        expectEquals (texts (e), juce::String (R"("null" "null")"));
        expectEquals (json (toCanonical (e)["errors"]), juce::String (R"([{"code":"runtime-error","statementId":"root"},{"code":"runtime-error","statementId":"root"}])"));

        // Ledger 70: spec 8.2 on a function's result, as on a component's props.
        beginTest ("functions: a result is filled from the defaults in `returns`");
        e = evaluateWith (lib, "root = Stack([Text(@Pick().label), Text(@Pick().size)])", fns);
        expectEquals (texts (e), juce::String (R"("x" "md")"));
        expectEquals (json (toCanonical (e)["errors"]), juce::String ("[]"));

        beginTest ("functions: a throw that is not a std::exception (an int) is a runtime-error and null too");
        const FunctionMap intThrow { { "Boom", [] (const juce::Array<juce::var>&) -> juce::var { throw 42; } } };
        e = evaluateWith (lib, "root = Stack([Text(@Boom() == null ? \"null\" : \"x\")])", intThrow);
        expectEquals (texts (e), juce::String (R"("null")"));
        expectEquals (json (toCanonical (e)["errors"]), juce::String (R"([{"code":"runtime-error","statementId":"root"}])"));
    }

    /** Spec 6.3: a library action with any invalid argument does nothing. */
    void actionArguments (const Library& fixtures)
    {
        const auto step = [] (const Evaluated& e) -> const ActionStep*
        {
            const auto* action = asAction (e.root["children"][0]["action"]);
            return action != nullptr && action->steps.size() == 1 ? &action->steps.front() : nullptr;
        };

        beginTest ("actions: a literal misfit makes the action inert and reports type-mismatch");
        auto e = evaluateWith (fixtures, "root = Stack([Button(\"C\", @CopyToClipboard(3))])", {});
        expect (step (e) != nullptr && step (e)->inert);
        expectEquals (json (toCanonical (e)["errors"]), juce::String (R"([{"code":"type-mismatch","statementId":"root"}])"));

        beginTest ("actions: a required argument null when built makes it inert with no error");
        e = evaluateWith (fixtures, "root = Stack([Button(\"C\", @CopyToClipboard($unset))])", {});
        expect (step (e) != nullptr && step (e)->inert);
        expect (e.errors.empty(), json (toCanonical (e)["errors"]));

        beginTest ("actions: extra arguments are only dropped");
        e = evaluateWith (fixtures, "root = Stack([Button(\"C\", @CopyToClipboard(\"t\", \"x\"))])", {});
        expect (step (e) != nullptr && ! step (e)->inert);
        expectEquals (step (e) != nullptr ? json (juce::var (step (e)->args)) : juce::String(), juce::String (R"(["t"])"));
        expectEquals (json (toCanonical (e)["errors"]), juce::String (R"([{"code":"excess-args","statementId":"root"}])"));

        const auto lib = argumentLibrary();

        beginTest ("actions: an invalid optional argument makes it inert even with a default; a missing one takes it");
        e = evaluateWith (lib, "root = Stack([Button(\"N\", @Notify(\"x\", 5))])", {});
        expect (step (e) != nullptr && step (e)->inert);
        expectEquals (json (toCanonical (e)["errors"]), juce::String (R"([{"code":"type-mismatch","statementId":"root"}])"));
        e = evaluateWith (lib, "root = Stack([Button(\"N\", @Notify(\"x\"))])", {});
        expect (step (e) != nullptr && ! step (e)->inert);
        expectEquals (step (e) != nullptr ? json (juce::var (step (e)->args)) : juce::String(), juce::String (R"(["x","info"])"));

        const auto action = [] (const Evaluated& ev) { return ev.root["children"][0]["action"]; };
        const auto liveSteps = [] (const juce::var& value)
        {
            juce::StringArray live;

            if (const auto* a = asAction (value))
                for (const auto& s : a->steps)
                    if (! s.inert)
                        live.add (s.action + json (juce::var (s.args)));

            return live.joinIntoString (" ");
        };

        beginTest ("actions: an inert step is left out of the canonical summary (the reference's empty plan)");
        e = evaluateWith (lib, "root = Stack([Button(\"N\", @Notify(\"x\", 5))])", {});
        expectEquals (json (toCanonical (e)["root"]["props"]["children"][0]["props"]["action"]), juce::String (R"({"actions":[]})"));

        beginTest ("actions: serializing an inert action and parsing it again gives no live step");
        auto source = serializeProgram (e, lib);
        expect (source.contains ("Action([])"), source);
        auto again = evaluateWith (lib, source, {});
        expect (asAction (action (again)) != nullptr, source);
        expectEquals (liveSteps (action (again)), juce::String(), source);

        beginTest ("actions: Action([valid, inert]) keeps only the valid step, canonically and through a round trip");
        e = evaluateWith (lib, "root = Stack([Button(\"N\", Action([@Notify(\"x\"), @Notify(\"y\", 5)]))])", {});
        expectEquals (json (toCanonical (e)["root"]["props"]["children"][0]["props"]["action"]),
                      juce::String (R"({"actions":[{"action":"Notify","args":["x","info"]}]})"));
        source = serializeProgram (e, lib);
        again = evaluateWith (lib, source, {});
        expectEquals (liveSteps (action (again)), juce::String (R"(Notify["x","info"])"), source);
        expect (again.errors.empty(), source + " " + json (toCanonical (again)["errors"]));
    }

    static Evaluated evaluateLive (const Library& lib, const juce::String& text, const LiveInputs& live)
    {
        StreamParser p;
        p.push (text);
        p.end();
        return evaluate (p.snapshot(), lib, {}, live);
    }

    static juce::StringArray errorCodes (const Evaluated& e)
    {
        juce::StringArray codes;

        for (const auto& d : e.errors)
            codes.add (d.code + ":" + d.statementId);

        return codes;
    }

    /** Task 9: evaluating with current state, query results and mutation status (design 6.7). */
    void liveState (const Library& fixtures)
    {
        const auto lib = library();

        beginTest ("live state: $q renders its live value while state still reports the default");
        LiveInputs live;
        live.state = juce::JSON::parse (R"({"$q":"late"})");
        auto e = evaluateLive (lib, "$q = \"early\"\nroot = Stack([Text($q)])", live);
        auto r = toCanonical (e);
        expectEquals (json (r["root"]["props"]["children"]), juce::String (R"([{"type":"Text","props":{"text":"late"}}])"));
        expectEquals (json (r["state"]), juce::String (R"({"$q":"early"})"));

        beginTest ("live state: a query reference reads queryResults when present, its defaults otherwise");
        const juce::String program = "root = Stack([Text(t.label)])\nt = Query(\"tool\", {}, {label: \"d\"})";
        r = toCanonical (evaluateLive (lib, program, {}));
        expectEquals (json (r["root"]["props"]["children"]), juce::String (R"([{"type":"Text","props":{"text":"d"}}])"));
        live = {};
        live.queryResults["t"] = juce::JSON::parse (R"({"label":"live"})");
        r = toCanonical (evaluateLive (lib, program, live));
        expectEquals (json (r["root"]["props"]["children"]), juce::String (R"([{"type":"Text","props":{"text":"live"}}])"));

        beginTest ("live state: a mutation reference reads its live { status, data, error }, idle otherwise");
        const juce::String saving = "root = Stack([Text(m.status)])\nm = Mutation(\"save\", {})";
        r = toCanonical (evaluateLive (lib, saving, {}));
        expectEquals (json (r["root"]["props"]["children"][0]["props"]["text"]), juce::String (R"("idle")"));
        live = {};
        live.mutations["m"] = juce::JSON::parse (R"({"status":"success","data":1,"error":null})");
        r = toCanonical (evaluateLive (lib, saving, live));
        expectEquals (json (r["root"]["props"]["children"][0]["props"]["text"]), juce::String (R"("success")"));

        beginTest ("requests: actions/006 lists listTickets with { status: \"open\" }");
        const auto input = juce::File (OPENUI_FIXTURES_DIR).getChildFile ("actions/006-query-rerun-on-state/input.oui").loadFileAsString();
        e = evaluateLive (fixtures, input, {});
        expectEquals ((int) e.requests.size(), 1);

        if (e.requests.size() == 1)
        {
            const auto& q = e.requests[0];
            expectEquals (q.statement, juce::String ("tickets"));
            expectEquals (q.tool, juce::String ("listTickets"));
            expectEquals (json (q.args), juce::String (R"({"status":"open"})"));
            expect (! q.mutation && ! q.inCycle && q.readsQueries.isEmpty());
        }

        beginTest ("requests: args read live state; a mutation is listed as one");
        live = {};
        live.state = juce::JSON::parse (R"({"$status":"closed"})");
        e = evaluateLive (fixtures, input + "\nsave = Mutation(\"saveTicket\", {s: $status})", live);
        expectEquals ((int) e.requests.size(), 2);

        if (e.requests.size() == 2)
        {
            expectEquals (json (e.requests[0].args), juce::String (R"({"status":"closed"})"));
            expect (e.requests[1].mutation && e.requests[1].tool == "saveTicket");
            expectEquals (json (e.requests[1].args), juce::String (R"({"s":"closed"})"));
        }

        beginTest ("query-cycle: two queries reading each other are both reported and marked; one reading them only waits");
        e = evaluateLive (lib, "root = Stack([])\na = Query(\"t\", {x: b.data}, {})\nb = Query(\"t\", {x: a.data}, {})\n"
                               "c = Query(\"t\", {x: a.data}, {})", {});
        expectEquals (errorCodes (e).joinIntoString (","), juce::String ("query-cycle:a,query-cycle:b"));
        expect (! e.unresolved.contains ("a") && ! e.unresolved.contains ("b"), "materialize.ts: a query read is a runtime ref: " + e.unresolved.joinIntoString (","));
        expectEquals ((int) e.requests.size(), 3);

        if (e.requests.size() == 3)
        {
            expect (e.requests[0].inCycle && e.requests[1].inCycle && ! e.requests[2].inCycle);
            expectEquals (e.requests[2].readsQueries.joinIntoString (","), juce::String ("a"));
        }

        beginTest ("query-cycle: a query reading its own result, also through a value statement");
        e = evaluateLive (lib, "root = Stack([])\nself = Query(\"t\", {x: via}, {})\nvia = self.data", {});
        expectEquals (errorCodes (e).joinIntoString (","), juce::String ("query-cycle:self"));
        expect (! e.unresolved.contains ("self"), e.unresolved.joinIntoString (","));

        beginTest ("requests: a mistake in a query's args is reported under the query's name; the request is still listed");
        e = evaluateLive (lib, "$status = \"open\"\nroot = Stack([])\nt = Query(\"listTickets\", {status: @Lowr($status)}, {})", {});
        expectEquals (errorCodes (e).joinIntoString (","), juce::String ("unknown-function:t"));
        expectEquals ((int) e.requests.size(), 1);

        if (e.requests.size() == 1)
            expectEquals (json (e.requests[0].args), juce::String (R"({"status":null})"));

        beginTest ("requests: a mistake in a statement first read by the args belongs to that statement");
        e = evaluateLive (lib, "root = Stack([])\nt = Query(\"t\", {x: helper}, {})\nhelper = @Lowr(\"a\")", {});
        expectEquals (errorCodes (e).joinIntoString (","), juce::String ("unknown-function:helper"));

        beginTest ("requests: a query reading its own result in its args reads that result, not a cut");
        const juce::String selfRead = "root = Stack([])\nq = Query(\"t\", {x: q.n}, {n: 3})";
        e = evaluateLive (lib, selfRead, {});
        expectEquals (errorCodes (e).joinIntoString (","), juce::String ("query-cycle:q"));

        if (e.requests.size() == 1)
            expect (juce::exactlyEqual ((double) e.requests[0].args["x"], 3.0), json (e.requests[0].args));

        live = {};
        live.queryResults["q"] = juce::JSON::parse (R"({"n":7})");
        e = evaluateLive (lib, selfRead, live);
        expectEquals (errorCodes (e).joinIntoString (","), juce::String ("query-cycle:q"));

        if (e.requests.size() == 1)
            expect (juce::exactlyEqual ((double) e.requests[0].args["x"], 7.0), json (e.requests[0].args));

        beginTest ("evaluateExpression: a cloned $n + 1 with live $n = 4 gives 5");
        StreamParser p;
        p.push ("$n = 0\nroot = Stack([])\nx = $n + 1");
        p.end();
        const auto snapshot = p.snapshot();
        std::unique_ptr<Node> expression;

        for (const auto* s : snapshot.statements)
            if (s->name == "x")
                expression = s->value->clone();

        expect (expression != nullptr);

        if (expression != nullptr)
        {
            live = {};
            live.state = juce::JSON::parse (R"({"$n":4})");
            const auto five = evaluateExpression (*expression, snapshot, lib, {}, live);
            expect (isNumber (five) && juce::exactlyEqual ((double) five, 5.0), five.toString());
            const auto one = evaluateExpression (*expression, snapshot, lib, {}, {});   // no live input: the declared default
            expect (isNumber (one) && juce::exactlyEqual ((double) one, 1.0), one.toString());
        }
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
